"""RTL mutation testing: does the random testbench notice when the design is wrong?

Each mutation below is a small, plausible bug. For each one this script copies rtl/ into
build/mut/<name>/, applies the edit (which must match exactly once), regenerates the CXXRTL
model, rebuilds tb_random and runs it. A mutation is "killed" if any testbench in the suite
(tb_pe, tb_array, tb_top, tb_random) fails or hangs. A surviving mutation means either a
hole in the verification or an equivalent mutant (a change with no observable effect).

    python3 scripts/mutation_test.py [N] [seed] [jobs]
"""
from __future__ import annotations

import os
import shutil
import subprocess
import sys

MUTATIONS = [
    ("pe: zero-extend product", "rtl/pe.v",
     "acc <= acc + {{(ACCW-2*AW){prod[2*AW-1]}}, prod};", "acc <= acc + {{(ACCW-2*AW){1'b0}}, prod};"),
    ("pe: accumulate if either valid", "rtl/pe.v",
     "else if (a_vin && b_vin)", "else if (a_vin || b_vin)"),
    ("pe: clear loses to accumulate", "rtl/pe.v",
     """            if (clear)
                acc <= 0;
            else if (a_vin && b_vin)
                acc <= acc + {{(ACCW-2*AW){prod[2*AW-1]}}, prod};  // sign-extend product""",
     """            if (a_vin && b_vin)
                acc <= acc + {{(ACCW-2*AW){prod[2*AW-1]}}, prod};
            else if (clear)
                acc <= 0;"""),
    ("skew: lane 1 not delayed", "rtl/skew.v",
     "else begin d <= din[i*W +: W]; v <= vin[i]; end", "else begin d <= d; v <= v; end"),
    # FLUSH = 2N-2 and then N-1 both survived earlier runs. Neither is a bug: row r is final
    # r+N-1 edges after the last beat and is presented r cycles into DRAIN, so any
    # FLUSH >= N-1 is correct (the current 2N-1 is conservative). The real boundary is N-2.
    ("ctrl: flush shorter than N-1", "rtl/systolic_gemm.v",
     "localparam FLUSH_CYCLES = 2*N - 1;", "localparam FLUSH_CYCLES = N - 2;"),
    ("ctrl: rows drained in reverse", "rtl/systolic_gemm.v",
     "assign out_row = acc[row*N*ACCW +: N*ACCW];", "assign out_row = acc[(N-1-row)*N*ACCW +: N*ACCW];"),
    ("ctrl: accepts input during flush", "rtl/systolic_gemm.v",
     "assign in_ready  = (state == S_LOAD);", "assign in_ready  = (state == S_LOAD) || (state == S_FLUSH);"),
    ("ctrl: k_len=0 goes to LOAD", "rtl/systolic_gemm.v",
     "state <= (k_left == 0) ? S_FLUSH : S_LOAD;", "state <= S_LOAD;"),
    ("ctrl: never clears accumulators", "rtl/systolic_gemm.v",
     ".clear(state == S_CLEAR)", ".clear(1'b0)"),
]


def run(cmd: list[str], timeout: int) -> tuple[int, str]:
    try:
        p = subprocess.run(cmd, capture_output=True, text=True, timeout=timeout)
        return p.returncode, p.stdout + p.stderr
    except subprocess.TimeoutExpired:
        return -999, "timeout"


def main() -> int:
    n = sys.argv[1] if len(sys.argv) > 1 else "4"
    seed = sys.argv[2] if len(sys.argv) > 2 else "1"
    jobs = sys.argv[3] if len(sys.argv) > 3 else "150"
    yosys = shutil.which("yosys") or "yowasp-yosys"
    inc = subprocess.run(["scripts/cxxrtl_include.sh"], capture_output=True, text=True).stdout.strip()
    survived = 0
    print(f"| mutation | result |\n|---|---|")
    for name, path, old, new in MUTATIONS:
        d = os.path.join("build", "mut", name.split(":")[0] + "_" + str(abs(hash(name)) % 10**6))
        shutil.rmtree(d, ignore_errors=True)
        shutil.copytree("rtl", os.path.join(d, "rtl"))
        target = os.path.join(d, path)
        src = open(target).read()
        assert src.count(old) == 1, f"mutation {name!r}: pattern found {src.count(old)} times"
        open(target, "w").write(src.replace(old, new))
        rtl = " ".join(sorted(os.path.join(d, "rtl", f) for f in os.listdir(os.path.join(d, "rtl"))))
        cc = os.path.join(d, "top.cc")
        rc, out = run([yosys, "-q", "-p", f"read_verilog {rtl}; hierarchy -top systolic_gemm -chparam N {n}; "
                       f"proc; flatten; write_cxxrtl {cc}"], 300)
        if rc != 0:
            print(f"| {name} | killed (does not elaborate) |")
            continue
        # The PE and array testbenches need their own generated models.
        pe_cc, arr_cc = os.path.join(d, "pe.cc"), os.path.join(d, "array.cc")
        run([yosys, "-q", "-p", f"read_verilog {rtl}; hierarchy -top pe; proc; write_cxxrtl {pe_cc}"], 300)
        run([yosys, "-q", "-p", f"read_verilog {rtl}; hierarchy -top array_core -chparam N {n}; "
             f"proc; flatten; write_cxxrtl {arr_cc}"], 300)
        os.makedirs(os.path.join(d, "build"), exist_ok=True)
        shutil.copy(pe_cc, os.path.join(d, "build", "pe.cc"))  # tb_pe includes "build/pe.cc"
        cxx = ["c++", "-std=c++14", "-O1", f"-I{inc}", "-Isim", "-w", f"-DN_PE={n}"]
        benches = [
            ("tb_pe", cxx + [f"-I{d}", "sim/tb_pe.cpp"], []),
            ("tb_array", cxx + ["-I.", f'-DARRAY_CC="{arr_cc}"', "sim/tb_array.cpp"], []),
            ("tb_top", cxx + ["-I.", f'-DTOP_CC="{cc}"', "sim/tb_top.cpp"], []),
            ("tb_random", cxx + ["-I.", f'-DTOP_CC="{cc}"', "sim/tb_random.cpp"], [seed, jobs]),
        ]
        killed_by = []
        for tb_name, compile_cmd, args in benches:
            exe = os.path.join(d, tb_name)
            rc, out = run(compile_cmd + ["-o", exe], 300)
            assert rc == 0, out
            rc, out = run([exe] + args, 120)
            if rc != 0:
                killed_by.append(tb_name)
        if killed_by:
            print(f"| {name} | killed by {', '.join(killed_by)} |")
        else:
            survived += 1
            print(f"| {name} | **SURVIVED** |")
    print(f"\n{len(MUTATIONS) - survived}/{len(MUTATIONS)} mutations killed (N={n}, seed={seed}, jobs={jobs})")
    return 1 if survived else 0


if __name__ == "__main__":
    sys.exit(main())
