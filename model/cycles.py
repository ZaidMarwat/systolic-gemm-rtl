"""Analytic cycle model of systolic_gemm, checked against simulation by
scripts/check_cycle_model.py.

One job (one N x N output tile, K beats, no input gaps or output stalls), counted from the
cycle `start` is sampled to the cycle `done` pulses:

    1 (IDLE sees start) + 1 (CLEAR) + K (LOAD) + (N-1) (FLUSH) + N (DRAIN)  =  K + 2N + 1

A full M x Ncols x K GEMM is split by the host into ceil(M/N) * ceil(Ncols/N) jobs, each
streaming all K beats (edge tiles are zero-padded), issued back to back.
"""
from __future__ import annotations

import math


def job_cycles(n: int, k: int, flush: int | None = None) -> int:
    flush = n - 1 if flush is None else flush
    return 1 + 1 + k + flush + n


def gemm_cycles(n: int, m: int, ncols: int, k: int, flush: int | None = None) -> int:
    tiles = math.ceil(m / n) * math.ceil(ncols / n)
    return tiles * job_cycles(n, k, flush)


def utilization(n: int, m: int, ncols: int, k: int, flush: int | None = None) -> float:
    """Useful MACs / (PEs x cycles). The ceiling is K / (K + 2N + 1) for exact tiles."""
    return (m * ncols * k) / (n * n * gemm_cycles(n, m, ncols, k, flush))
