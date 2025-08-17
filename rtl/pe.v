// Processing element of an output-stationary systolic array.
//
// Every cycle it passes its A operand right and its B operand down (registered, so a value
// moves one PE per cycle), and if both operands are valid it accumulates their product
// into its own 32-bit accumulator. The accumulator stays put ("output-stationary") until it
// is read out. Operands are signed 8-bit; products are signed 16-bit.
//
// Width check: |a*b| <= 128*128 = 2^14, so K products fit in 32 bits for K < 2^17.
`default_nettype none
module pe #(
    parameter AW = 8,      // operand width
    parameter ACCW = 32    // accumulator width
) (
    input  wire                   clk,
    input  wire                   rst,     // synchronous, active high
    input  wire                   clear,   // zero the accumulator (start of a new tile)
    input  wire signed [AW-1:0]   a_in,
    input  wire                   a_vin,
    input  wire signed [AW-1:0]   b_in,
    input  wire                   b_vin,
    output reg  signed [AW-1:0]   a_out,
    output reg                    a_vout,
    output reg  signed [AW-1:0]   b_out,
    output reg                    b_vout,
    output reg  signed [ACCW-1:0] acc
);
    wire signed [2*AW-1:0] prod = a_in * b_in;

    always @(posedge clk) begin
        if (rst) begin
            a_out <= 0; a_vout <= 1'b0;
            b_out <= 0; b_vout <= 1'b0;
            acc   <= 0;
        end else begin
            a_out <= a_in; a_vout <= a_vin;
            b_out <= b_in; b_vout <= b_vin;
            if (clear)
                acc <= 0;
            else if (a_vin && b_vin)
                acc <= acc + {{(ACCW-2*AW){prod[2*AW-1]}}, prod};  // sign-extend product
        end
    end
endmodule
`default_nettype wire
