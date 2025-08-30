### Processing element alone

617 cells (50 flip-flops), logic depth 65.

Gate mix: NAND 227, XOR 132, AND 105, XNOR 48, OR 39, SDFFE_PP0P 32, SDFF_PP0 18, NOT 10, NOR 4, MUX 2

### Whole accelerator (`systolic_gemm`)

| N | PEs | cells | flip-flops | cells per PE | logic depth |
|---|---|---|---|---|---|
| 1 | 1 | 874 | 68 | 874 | 57 |
| 2 | 4 | 2,935 | 214 | 734 | 65 |
| 4 | 16 | 11,361 | 842 | 710 | 65 |
| 8 | 64 | 45,630 | 3,442 | 713 | 65 |
