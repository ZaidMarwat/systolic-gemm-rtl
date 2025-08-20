// N x N output-stationary systolic array of `pe`s.
//
// A enters on the west edge (one int8 per row), moves east one PE per cycle.
// B enters on the north edge (one int8 per column), moves south one PE per cycle.
// PE(i, j) accumulates C[i][j]. Accumulators are exposed flat, row-major:
// acc[(i*N + j)*ACCW +: ACCW] = C[i][j].
// Inputs are expected already skewed (see skew.v / array_core.v).
`default_nettype none
module systolic_array #(
    parameter N = 4,
    parameter AW = 8,
    parameter ACCW = 32
) (
    input  wire                  clk,
    input  wire                  rst,
    input  wire                  clear,
    input  wire [N*AW-1:0]       a_west,
    input  wire [N-1:0]          a_west_v,
    input  wire [N*AW-1:0]       b_north,
    input  wire [N-1:0]          b_north_v,
    output wire [N*N*ACCW-1:0]   acc
);
    // Horizontal links: ah[i*(N+1) + j] is the A operand entering PE(i, j); column N is the
    // unused east edge. Vertical links likewise: bv[j*(N+1) + i] enters PE(i, j) from above.
    wire [AW-1:0] ah  [0:N*(N+1)-1];
    wire          ahv [0:N*(N+1)-1];
    wire [AW-1:0] bv  [0:N*(N+1)-1];
    wire          bvv [0:N*(N+1)-1];

    genvar i, j;
    generate
        for (i = 0; i < N; i = i + 1) begin : edge_w
            assign ah[i*(N+1)]  = a_west[i*AW +: AW];
            assign ahv[i*(N+1)] = a_west_v[i];
        end
        for (j = 0; j < N; j = j + 1) begin : edge_n
            assign bv[j*(N+1)]  = b_north[j*AW +: AW];
            assign bvv[j*(N+1)] = b_north_v[j];
        end
        for (i = 0; i < N; i = i + 1) begin : row
            for (j = 0; j < N; j = j + 1) begin : col
                pe #(.AW(AW), .ACCW(ACCW)) u_pe (
                    .clk(clk), .rst(rst), .clear(clear),
                    .a_in (ah [i*(N+1) + j]),   .a_vin (ahv[i*(N+1) + j]),
                    .b_in (bv [j*(N+1) + i]),   .b_vin (bvv[j*(N+1) + i]),
                    .a_out(ah [i*(N+1) + j+1]), .a_vout(ahv[i*(N+1) + j+1]),
                    .b_out(bv [j*(N+1) + i+1]), .b_vout(bvv[j*(N+1) + i+1]),
                    .acc  (acc[(i*N + j)*ACCW +: ACCW])
                );
            end
        end
    endgenerate
endmodule
`default_nettype wire
