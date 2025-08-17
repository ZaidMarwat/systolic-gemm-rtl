# systolic-gemm-rtl

An int8 matrix-multiply accelerator in Verilog: an output-stationary systolic array,
verified against a golden model.

Work in progress. So far: the processing element (`rtl/pe.v`), a Python golden model, a
Yosys lint pass, and a CXXRTL testbench for the PE.

```bash
pip install yowasp-yosys numpy   # or install yosys natively
make test
```
