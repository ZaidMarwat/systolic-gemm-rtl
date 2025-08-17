"""Golden model for the systolic GEMM: what the hardware must compute, bit for bit.

C[M, N] (int32) = A[M, K] (int8) @ B[K, N] (int8), with wrap-around on int32 overflow
(the hardware accumulator is 32 bits; within the supported K < 2**17 it never overflows).
"""
from __future__ import annotations

import numpy as np


def gemm_int8(a: np.ndarray, b: np.ndarray) -> np.ndarray:
    assert a.dtype == np.int8 and b.dtype == np.int8
    assert a.shape[1] == b.shape[0]
    # Accumulate in int64, then wrap to int32 like the 32-bit accumulator would.
    return (a.astype(np.int64) @ b.astype(np.int64)).astype(np.int32)


def random_operands(m: int, n: int, k: int, rng: np.random.Generator, extreme_frac: float = 0.1):
    """int8 operands, with a fraction forced to -128/127 to exercise the sign corners."""
    def draw(shape):
        x = rng.integers(-128, 128, size=shape, dtype=np.int16)
        mask = rng.random(shape) < extreme_frac
        x[mask] = rng.choice(np.array([-128, 127], dtype=np.int16), size=int(mask.sum()))
        return x.astype(np.int8)
    return draw((m, k)), draw((k, n))
