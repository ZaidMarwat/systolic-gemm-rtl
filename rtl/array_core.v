// Skew buffers in front of the systolic array. Feed it unskewed vectors:
// on beat k, a_vec lane i = A[i][k] and b_vec lane j = B[k][j], with a_v/b_v set.
// After the last beat, C is complete in `acc` 2N-1 cycles later (see the README timing
// note): the last pair reaches PE(N-1, N-1) after (N-1) skew + (N-1) hops, plus 1 cycle
// to accumulate.
`default_nettype none
module array_core #(
    parameter N = 4,
    parameter AW = 8,
    parameter ACCW = 32
) (
    input  wire                clk,
    input  wire                rst,
    input  wire                clear,
    input  wire [N*AW-1:0]     a_vec,
    input  wire                a_v,
    input  wire [N*AW-1:0]     b_vec,
    input  wire                b_v,
    output wire [N*N*ACCW-1:0] acc
);
    wire [N*AW-1:0] a_sk, b_sk;
    wire [N-1:0]    a_skv, b_skv;

    skew #(.LANES(N), .W(AW)) u_skew_a (.clk(clk), .rst(rst), .din(a_vec), .vin({N{a_v}}),
                                        .dout(a_sk), .vout(a_skv));
    skew #(.LANES(N), .W(AW)) u_skew_b (.clk(clk), .rst(rst), .din(b_vec), .vin({N{b_v}}),
                                        .dout(b_sk), .vout(b_skv));
    systolic_array #(.N(N), .AW(AW), .ACCW(ACCW)) u_array (
        .clk(clk), .rst(rst), .clear(clear),
        .a_west(a_sk), .a_west_v(a_skv), .b_north(b_sk), .b_north_v(b_skv), .acc(acc));
endmodule
`default_nettype wire
