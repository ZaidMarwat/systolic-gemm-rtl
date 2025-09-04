# systolic-gemm-rtl

A parameterized int8 matrix-multiply accelerator in Verilog-2005: an N x N
output-stationary systolic array with skew buffers and a ready/valid controller. It is
verified at three levels against a golden model, stress-tested with constrained-random
stimulus and functional coverage, checked with RTL mutation testing, modeled
cycle-exactly, and synthesized to generic gates to study area and logic depth vs N.

## Problem

Matrix multiply dominates neural-network inference, and systolic arrays (as in Google's
TPU) are the classic hardware answer. Each processing element (PE) only talks to its
neighbours, so the design scales without long wires. The interesting engineering is less
the multiply than the timing: data must be skewed so the right operands meet in the right
PE on the right cycle, the controller must know exactly when results are final, and the
verification must prove all of that across sizes, stalls and corner values.

## Design

```
            b_vec (row k of B)                     PE(i,j): acc += a*b when both valid
               | | | |                                     passes a -> east, b -> south
        +------v-v-v-v------+                              (one register per hop)
        |  skew (lane j: j) |
        +------+-+-+-+------+
a_vec   |      v v v v      |
(col k  |  +-->PE-PE-PE-PE  |      acc of PE(i,j) = C[i][j]  (output-stationary)
 of A)  |  |   |  |  |  |   |
  ----->|skew->PE-PE-PE-PE  |      controller: IDLE -> CLEAR -> LOAD (K beats)
 (lane  |  |   |  |  |  |   |                   -> FLUSH (N-1) -> DRAIN (N rows) -> IDLE
  i: i) |  +-->PE-PE-PE-PE  |
        |      ...          |----> out_row (one row of C per transfer)
        +-------------------+
```

| File | Role |
|---|---|
| `rtl/pe.v` | Signed 8x8 multiply, 32-bit accumulate, registered pass-through of A and B with valid bits |
| `rtl/skew.v` | Lane i delayed i cycles, so A[i][k] and B[k][j] meet in PE(i,j) |
| `rtl/systolic_array.v` | N x N grid of PEs |
| `rtl/array_core.v` | Skew buffers + array |
| `rtl/systolic_gemm.v` | Top level: `start/k_len/busy/done`, ready/valid input beats, ready/valid output rows |
| `model/golden.py`, `model/cycles.py` | Bit-exact golden model and the analytic cycle model |

**Timing.** PE(i,j) accumulates beat k on the (i+j)-th rising edge after the edge that
accepted it. Row r of C is therefore final r+N-1 edges after the last beat. DRAIN presents
row r r cycles after it starts, so the controller only needs to wait N-1 cycles (FLUSH),
not the 2N-2 the whole tile needs. A job takes **K + 2N + 1 cycles** from `start` to `done`.

**Width.** |a*b| <= 2^14, so a 32-bit accumulator is exact for K < 2^17. `k_len` is 16 bits.

## Verification

| Level | Testbench | What it checks |
|---|---|---|
| PE | `sim/tb_pe.cpp` | valid gating, sign corners (-128*-128, -128*127), pass-through latency, clear priority, 1000 extreme accumulations |
| Array | `sim/tb_array.cpp` | identity, random K in {1,2,N,17,64}, all -128, bubbles, back-to-back tiles; exact 2N-2 drain latency (a 2N-3 negative control must fail) |
| Top | `sim/tb_top.cpp` + `sim/gemm_driver.h` | full protocol: K = 0, input gaps, output backpressure; the driver checks ordering, `done` once, no input accepted when none is owed |
| Random | `sim/tb_random.cpp` | constrained-random jobs, scoreboard, 17 functional-coverage bins; fails on any coverage hole |
| Tiled | `sim/tb_tiled.cpp` + `scripts/check_cycle_model.py` | arbitrary M x Ncols x K via host tiling; cycles must **equal** the model |
| Mutation | `scripts/mutation_test.py` | 9 injected RTL bugs; every testbench runs against each mutant |
| 2nd simulator | `tests/cocotb/` (Icarus) | same checks from Python. **UNRUN locally**, runs in CI |

All CXXRTL testbenches run for N = 1, 3, 4 and 8. Simulation uses Yosys CXXRTL (Verilog
compiled to C++), so the only install is `pip install yowasp-yosys`.

## How to run

```bash
pip install -r requirements.txt      # numpy, yowasp-yosys (cocotb only for the Icarus flow)
make test      # lint, all directed testbenches, 1 random seed, cycle-model check, Python tests
make random    # 3 seeds x 300 jobs x N in {1,3,4,8}
make mutate    # 9 injected bugs, each must be caught
make cycles    # cycle model vs simulation, 9 shapes x 4 sizes
make synth     # generic-gate synthesis -> results/synth.md

make -C tests/cocotb N=4             # needs Icarus Verilog
```

## Results

All from recorded runs on an Apple M1 (see `MILESTONE.md` records in the build history).

**Functional.** `make random`: 12 runs (3 seeds x N in {1,3,4,8}, 300 jobs each) with 0
failures and no coverage holes, for example 19,200 checked results per seed at N=8.
`make mutate`: **9/9 mutants killed**.

| mutation | caught by |
|---|---|
| zero-extend the product instead of sign-extend | tb_pe, tb_array, tb_top, tb_random |
| accumulate if either operand valid | tb_pe |
| clear loses to accumulate | tb_pe |
| skew lane 1 not delayed | tb_array, tb_top, tb_random |
| FLUSH shorter than N-1 | tb_top, tb_random |
| rows drained in reverse | tb_top, tb_random |
| in_ready high during FLUSH | tb_top, tb_random |
| k_len = 0 enters LOAD | tb_top, tb_random |
| accumulators never cleared | tb_top, tb_random |

**Cycle model.** 36/36 shape and size combinations matched `model/cycles.py` exactly. Selected rows:

| N | M x Ncols x K | cycles | PE utilization |
|---|---|---|---|
| 4 | 4x4x256 | 265 | 96.6% |
| 4 | 64x64x64 | 18,688 | 87.7% |
| 8 | 64x64x64 | 5,184 | 79.0% |
| 8 | 1x64x64 (decode-like, one row) | 648 | 9.9% |

Shortening FLUSH from 2N-1 to N-1 cut N=8, 64x64x64 from 5,696 to 5,184 cycles (-9%).
The one-row case shows why a square systolic array is a poor fit for batch-1 decode: 7 of
8 array rows multiply zero padding.

**Synthesis** (`results/synth.md`, Yosys `synth` + `abc` to 2-input gates; cell count is an
area proxy and `ltp` logic depth a critical-path proxy, with no PDK):

| N | PEs | cells | flip-flops | cells per PE | logic depth |
|---|---|---|---|---|---|
| 1 | 1 | 874 | 68 | 874 | 57 |
| 2 | 4 | 2,935 | 214 | 734 | 65 |
| 4 | 16 | 11,361 | 842 | 710 | 65 |
| 8 | 64 | 45,630 | 3,442 | 713 | 65 |

Area grows with N^2 at about 710 gates per PE, while logic depth stays flat. Every path
is register to one PE's multiply-accumulate to register, which is why the architecture
scales. The critical path is the 8x8 multiply feeding a 32-bit add in one cycle.

## Limitations

- **cocotb/Icarus results are UNRUN here.** Only the CXXRTL simulations ran locally.
- No real timing or area: generic-gate counts and logic depth only, no standard-cell
  library or place-and-route.
- No on-chip memory: operands stream in from outside and the host does the tiling. A real
  accelerator adds SRAM buffers, operand reuse across tiles and double buffering, so a new
  tile can load while the previous one drains.
- The PE is not pipelined, so the multiply and add sit in one cycle (depth 65).
- Equivalence and formal checks (e.g. SymbiYosys properties on the handshake) are not done.
  The verification is simulation-based.

## What I learned

- **Mutation testing tests the tests.** Four of nine bugs initially survived. Two were
  only visible at unit level. One exposed a real protocol hole (extra input beats silently
  dropped). One survived because the design was conservative: FLUSH could be shorter. That
  led to a 9% cycle saving.
- **Coverage tells you what you didn't test.** The first random run passed every check
  but never produced a large negative result, which coverage reported as a hole.
- **Know your simulator's semantics.** CXXRTL's `step()` can return before re-evaluating
  outputs that are combinational functions of registers. My early array testbench read
  them one cycle stale and reported a drain latency of 2N-1. A direct measurement showed the
  true value, 2N-2.

## License

MIT. See `LICENSE`.
