# systolic-gemm-rtl

An int8 matrix-multiply accelerator in Verilog: an output-stationary systolic array,
verified against a golden model.

Work in progress. So far: the processing element (`rtl/pe.v`), input skew buffers
(`rtl/skew.v`), the N x N array (`rtl/systolic_array.v`, `rtl/array_core.v`), a Python
golden model, Yosys lint, and CXXRTL testbenches for the PE and for arrays of size
N = 1, 3, 4 and 8. The top level (`rtl/systolic_gemm.v`) adds a controller with a
start/done handshake and ready/valid input and output streams.

```bash
pip install yowasp-yosys numpy   # or install yosys natively
make test
```
