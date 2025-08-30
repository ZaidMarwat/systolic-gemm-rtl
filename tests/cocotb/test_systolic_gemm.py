"""cocotb tests for systolic_gemm, run in Icarus Verilog (see tests/cocotb/Makefile).

The same checks as the CXXRTL testbenches, from Python: directed jobs, then constrained-
random jobs with input gaps and output stalls, scored against model.golden.gemm_int8.
This gives a second, independent simulator. Icarus is an event-driven 4-state simulator;
CXXRTL is a cycle-based 2-state one.
"""
from __future__ import annotations

import os
import random
import sys

import cocotb
import numpy as np
from cocotb.clock import Clock
from cocotb.triggers import FallingEdge, ReadOnly, RisingEdge

sys.path.insert(0, os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..")))
from model import cycles, golden  # noqa: E402

AW, ACCW = 8, 32


def pack(values, width: int) -> int:
    word = 0
    for i, v in enumerate(values):
        word |= (int(v) & ((1 << width) - 1)) << (i * width)
    return word


def unpack_signed(word: int, n: int, width: int) -> list[int]:
    out = []
    for i in range(n):
        v = (word >> (i * width)) & ((1 << width) - 1)
        out.append(v - (1 << width) if v >> (width - 1) else v)
    return out


async def reset(dut):
    dut.rst.value = 1
    dut.start.value = 0
    dut.in_valid.value = 0
    dut.out_ready.value = 0
    dut.k_len.value = 0
    dut.a_vec.value = 0
    dut.b_vec.value = 0
    for _ in range(2):
        await RisingEdge(dut.clk)
    dut.rst.value = 0


async def run_job(dut, n: int, a: np.ndarray, b: np.ndarray, gap=None, stall=None) -> tuple[np.ndarray, int]:
    """Drive one job; return (C, cycles from start to done). a: n x K, b: K x n (int8).

    Timing discipline: inputs change on the falling edge, combinational outputs are sampled
    in the ReadOnly phase just before the rising edge, and a transfer happens on the rising
    edge when both sides were ready. This avoids races between testbench writes and
    register updates.
    """
    k_len = a.shape[1]
    c = np.zeros((n, n), dtype=np.int64)
    await FallingEdge(dut.clk)
    dut.k_len.value = k_len
    dut.start.value = 1
    await RisingEdge(dut.clk)
    cycles_used, k, rows = 1, 0, 0
    gap_left = gap(0) if (gap and k_len) else 0
    stall_left = stall(0) if stall else 0
    while True:
        await FallingEdge(dut.clk)
        dut.start.value = 0
        offer = k < k_len and gap_left == 0
        if offer:
            dut.a_vec.value = pack(a[:, k], AW)
            dut.b_vec.value = pack(b[k, :], AW)
        dut.in_valid.value = int(offer)
        dut.out_ready.value = int(stall_left == 0)
        await ReadOnly()
        in_fire = offer and int(dut.in_ready.value) == 1
        out_valid = int(dut.out_valid.value) == 1
        if int(dut.in_ready.value):
            assert k < k_len, "in_ready high after all beats were accepted"
        if out_valid and stall_left == 0:
            r = int(dut.out_row_idx.value)
            assert r == rows, f"row {r} out of order (expected {rows})"
            c[r, :] = unpack_signed(int(dut.out_row.value), n, ACCW)
            rows += 1
            stall_left = stall(rows) if (stall and rows < n) else 0
        elif out_valid and stall_left > 0:
            stall_left -= 1
        if in_fire:
            k += 1
            gap_left = gap(k) if (gap and k < k_len) else 0
        elif k < k_len and gap_left > 0:
            gap_left -= 1
        await RisingEdge(dut.clk)
        cycles_used += 1
        await ReadOnly()
        if int(dut.done.value):
            break
    assert k == k_len and rows == n
    return c, cycles_used


def start_clock(dut):
    cocotb.start_soon(Clock(dut.clk, 10, unit="ns").start())


@cocotb.test()
async def directed(dut):
    n = int(dut.N.value)
    start_clock(dut)
    await reset(dut)
    rng = np.random.default_rng(0)
    for k_len in (1, n, 37):
        a, b = golden.random_operands(n, n, k_len, rng)
        c, cyc = await run_job(dut, n, a, b)
        np.testing.assert_array_equal(c, golden.gemm_int8(a, b))
        assert cyc == cycles.job_cycles(n, k_len), f"K={k_len}: {cyc} cycles, model {cycles.job_cycles(n, k_len)}"
    # k_len = 0: C must be zero
    c, _ = await run_job(dut, n, np.zeros((n, 0), np.int8), np.zeros((0, n), np.int8))
    assert not c.any()


@cocotb.test()
async def constrained_random(dut):
    n = int(dut.N.value)
    start_clock(dut)
    await reset(dut)
    rng = np.random.default_rng(int(os.environ.get("SEED", "1")))
    pyrng = random.Random(1)
    for _ in range(int(os.environ.get("JOBS", "60"))):
        k_len = pyrng.choice([0, 1, n, pyrng.randint(2, 64), pyrng.randint(65, 300)])
        a, b = golden.random_operands(n, n, k_len, rng, extreme_frac=pyrng.choice([0.0, 0.3, 1.0]))
        gap = (lambda _k: pyrng.choice([0, 0, 1, 3])) if pyrng.random() < 0.4 else None
        stall = (lambda _r: pyrng.randint(0, 4)) if pyrng.random() < 0.4 else None
        c, _ = await run_job(dut, n, a, b, gap, stall)
        np.testing.assert_array_equal(c, golden.gemm_int8(a, b))
