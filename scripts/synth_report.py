"""Synthesize the design with Yosys to a generic gate library and report area and depth.

    python3 scripts/synth_report.py [N ...]      (default: 1 2 4 8)

Flow: `synth -flatten` then `abc -g AND,NAND,OR,NOR,XOR,XNOR,MUX` maps logic to simple
2-input gates (plus MUX). There is no standard-cell library or wire-load model here, so:
  - "cells" is a technology-independent area proxy (gate count), not um^2;
  - "logic depth" is Yosys `ltp -noff`: the longest chain of gates between flip-flops or
    ports, a proxy for the critical path, not a timing number in ns.
Good for comparing design choices and scaling with N; not a substitute for real synthesis
with a PDK (e.g. OpenROAD + SKY130).
"""
from __future__ import annotations

import os
import re
import shutil
import subprocess
import sys

YOSYS = shutil.which("yosys") or "yowasp-yosys"
RTL = " ".join(sorted(os.path.join("rtl", f) for f in os.listdir("rtl") if f.endswith(".v")))


def synth(top: str, n: int | None) -> dict:
    os.makedirs("build", exist_ok=True)
    log = f"build/synth_{top}_{n or 0}.txt"
    chparam = f"chparam -set N {n} {top}; " if n else ""
    script = (f"read_verilog {RTL}; {chparam}synth -flatten -top {top}; "
              "abc -g AND,NAND,OR,NOR,XOR,XNOR,MUX; opt_clean; "
              f"tee -q -o {log} stat; tee -q -a {log} ltp -noff")
    subprocess.run([YOSYS, "-q", "-p", script], check=True, capture_output=True)
    text = open(log).read()
    cells = {m.group(2): int(m.group(1)) for m in re.finditer(r"^\s+(\d+)\s+.*?\$_(\w+)_", text, re.M)}
    total = int(re.search(r"^\s+(\d+)\s+cells$", text, re.M).group(1))
    depth = int(re.search(r"length=(\d+)", text).group(1))
    ffs = sum(v for k, v in cells.items() if "DFF" in k or k.startswith("SDFF"))
    return {"total": total, "ffs": ffs, "depth": depth, "cells": cells}


def main() -> None:
    sizes = [int(x) for x in sys.argv[1:]] or [1, 2, 4, 8]
    pe = synth("pe", None)
    print("### Processing element alone\n")
    print(f"{pe['total']} cells ({pe['ffs']} flip-flops), logic depth {pe['depth']}.\n")
    print("Gate mix: " + ", ".join(f"{k} {v}" for k, v in sorted(pe["cells"].items(), key=lambda kv: -kv[1])) + "\n")
    print("### Whole accelerator (`systolic_gemm`)\n")
    print("| N | PEs | cells | flip-flops | cells per PE | logic depth |")
    print("|---|---|---|---|---|---|")
    for n in sizes:
        r = synth("systolic_gemm", n)
        print(f"| {n} | {n*n} | {r['total']:,} | {r['ffs']:,} | {r['total']/(n*n):,.0f} | {r['depth']} |")


if __name__ == "__main__":
    main()
