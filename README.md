# systolic-gemm-rtl

An int8 matrix-multiply accelerator in Verilog: an output-stationary systolic array,
verified against a golden model.

Work in progress. So far: the processing element (`rtl/pe.v`), input skew buffers
(`rtl/skew.v`), the N x N array (`rtl/systolic_array.v`, `rtl/array_core.v`), a Python
golden model, Yosys lint, and CXXRTL testbenches for the PE and for arrays of size
N = 1, 3, 4 and 8. The top level (`rtl/systolic_gemm.v`) adds a controller with a
start/done handshake and ready/valid input and output streams.

Verification so far: directed testbenches per level, a constrained-random testbench with
functional coverage (`make random`), and RTL mutation testing (`make mutate`) that checks
the testbenches catch 9 injected bugs.

```bash
pip install yowasp-yosys numpy   # or install yosys natively
make test      # lint + directed + one random seed per size
make random    # 3 seeds x 300 jobs x N in {1,3,4,8}
make mutate    # inject 9 bugs, expect every one to be caught
make cycles    # tiled GEMMs; cycle counts must equal model/cycles.py exactly
make synth     # Yosys generic-gate synthesis, area and logic depth vs N -> results/synth.md
```

A second simulator: `tests/cocotb` runs cocotb tests under Icarus Verilog
(`make -C tests/cocotb N=4`). **UNRUN so far**: Icarus is not installed on the
development machine; CI runs it for N = 1, 3, 4, 8.

Cycle model (checked exactly in simulation): one N x N tile with K beats takes K + 2N + 1
cycles, and a full GEMM issues ceil(M/N) * ceil(Ncols/N) such jobs.
