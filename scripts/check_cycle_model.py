"""Run tiled GEMMs in simulation and require the cycle count to equal model/cycles.py exactly.

    python3 scripts/check_cycle_model.py        (expects build/tb_tiled_n{1,3,4,8} to exist)

Prints a markdown table with measured cycles, model cycles, and PE utilization.
"""
from __future__ import annotations

import csv
import io
import os
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from model import cycles  # noqa: E402

SHAPES = [(1, 1, 1), (4, 4, 1), (4, 4, 16), (4, 4, 256), (16, 16, 64), (5, 9, 10),
          (1, 64, 64), (64, 64, 64), (30, 17, 300)]


def main() -> int:
    rows, bad = [], 0
    for n in (1, 3, 4, 8):
        args = [str(x) for shape in SHAPES for x in shape]
        out = subprocess.run([f"build/tb_tiled_n{n}"] + args, capture_output=True, text=True)
        if out.returncode != 0:
            print(out.stdout, out.stderr)
            return 1
        for r in csv.DictReader(io.StringIO(out.stdout)):
            n_, m, nc, k, meas = (int(r[c]) for c in ("n", "m", "ncols", "k", "cycles"))
            model = cycles.gemm_cycles(n_, m, nc, k)
            old = cycles.gemm_cycles(n_, m, nc, k, flush=2 * n_ - 1)
            ok = model == meas and int(r["mismatches"]) == 0
            bad += not ok
            rows.append(f"| {n_} | {m}x{nc}x{k} | {meas} | {model} | {'yes' if ok else '**NO**'} | "
                        f"{100 * cycles.utilization(n_, m, nc, k):.1f}% | {old} |")
    print("| N | M x Ncols x K | measured cycles | model | match | PE utilization | cycles with old 2N-1 flush (model) |")
    print("|---|---|---|---|---|---|---|")
    print("\n".join(rows))
    print(f"\n{len(rows) - bad}/{len(rows)} shapes: results correct and cycles equal to the model")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
