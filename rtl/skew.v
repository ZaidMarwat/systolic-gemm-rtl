// Input skew buffer: lane i is delayed by i cycles (lane 0 passes straight through).
//
// Feeding row i of A (and column j of B) i cycles late is what makes A[i][k] and B[k][j]
// meet in PE(i, j) on the same cycle: both arrive at cycle k + i + j.
`default_nettype none
module skew #(
    parameter LANES = 4,
    parameter W = 8
) (
    input  wire               clk,
    input  wire               rst,
    input  wire [LANES*W-1:0] din,
    input  wire [LANES-1:0]   vin,
    output wire [LANES*W-1:0] dout,
    output wire [LANES-1:0]   vout
);
    genvar i;
    generate
        for (i = 0; i < LANES; i = i + 1) begin : lane
            if (i == 0) begin : passthru
                assign dout[W-1:0] = din[W-1:0];
                assign vout[0]     = vin[0];
            end else begin : delay
                // i-stage shift register, kept as flat vectors: stage s occupies
                // d[s*W +: W] and v[s]; stage 0 is newest, stage i-1 is the output.
                reg [i*W-1:0] d;
                reg [i-1:0]   v;
                if (i == 1) begin : one
                    always @(posedge clk)
                        if (rst) begin d <= {W{1'b0}}; v <= 1'b0; end
                        else begin d <= din[i*W +: W]; v <= vin[i]; end
                end else begin : many
                    always @(posedge clk)
                        if (rst) begin d <= {(i*W){1'b0}}; v <= {i{1'b0}}; end
                        else begin
                            d <= {d[(i-1)*W-1:0], din[i*W +: W]};
                            v <= {v[i-2:0], vin[i]};
                        end
                end
                assign dout[i*W +: W] = d[(i-1)*W +: W];
                assign vout[i]        = v[i-1];
            end
        end
    endgenerate
endmodule
`default_nettype wire
