// Top level: one N x N output tile of C = A @ B per job, with ready/valid streams.
//
//   1. Pulse `start` with `k_len` (number of K beats) while `busy` is low.
//   2. Send k_len beats on the input stream: beat k carries column k of A
//      (a_vec lane i = A[i][k]) and row k of B (b_vec lane j = B[k][j]).
//      A beat transfers on a cycle where in_valid && in_ready.
//   3. Receive N rows on the output stream: out_row lane j = C[row][j], row = out_row_idx.
//      A row transfers on a cycle where out_valid && out_ready.
//   4. `done` pulses for one cycle after the last row transfers.
//
// FSM: IDLE -> CLEAR (zero accumulators) -> LOAD (k_len beats) -> FLUSH (N-1 cycles) ->
// DRAIN (N rows) -> IDLE.
//
// Why FLUSH is only N-1 cycles: row r of C is final r+N-1 edges after the last beat (see
// array_core.v), and DRAIN presents row r r cycles after it starts, so the wait only has
// to cover row 0's N-1 edges; later rows finish while earlier rows are being read. (Earlier
// versions waited 2N-1, the time for the whole tile; mutation testing showed that was
// conservative.) For N = 1 the flush is empty and LOAD goes straight to DRAIN.
`default_nettype none
module systolic_gemm #(
    parameter N = 4,
    parameter AW = 8,
    parameter ACCW = 32,
    parameter KW = 16           // width of k_len: up to 2^16 - 1 beats
    // N <= 255: row and flush counters are 8 bits.
) (
    input  wire              clk,
    input  wire              rst,
    // control
    input  wire              start,
    input  wire [KW-1:0]     k_len,
    output wire              busy,
    output reg               done,
    // input stream
    input  wire              in_valid,
    output wire              in_ready,
    input  wire [N*AW-1:0]   a_vec,
    input  wire [N*AW-1:0]   b_vec,
    // output stream
    output wire              out_valid,
    input  wire              out_ready,
    output wire [N*ACCW-1:0] out_row,
    output wire [7:0]        out_row_idx
);
    localparam S_IDLE = 3'd0, S_CLEAR = 3'd1, S_LOAD = 3'd2, S_FLUSH = 3'd3, S_DRAIN = 3'd4;
    localparam FLUSH_CYCLES = N - 1;
    localparam S_AFTER_LOAD = (FLUSH_CYCLES == 0) ? S_DRAIN : S_FLUSH;

    reg [2:0]    state;
    reg [KW-1:0] k_left;     // beats still to accept in LOAD
    reg [7:0]    flush_left; // cycles still to wait in FLUSH
    reg [7:0]    row;        // row being presented in DRAIN

    wire beat = (state == S_LOAD) && in_valid;   // in_ready is high throughout LOAD
    wire take = (state == S_DRAIN) && out_ready; // out_valid is high throughout DRAIN

    assign busy      = (state != S_IDLE);
    assign in_ready  = (state == S_LOAD);
    assign out_valid = (state == S_DRAIN);
    assign out_row_idx = row;

    wire [N*N*ACCW-1:0] acc;
    assign out_row = acc[row*N*ACCW +: N*ACCW];

    array_core #(.N(N), .AW(AW), .ACCW(ACCW)) u_core (
        .clk(clk), .rst(rst), .clear(state == S_CLEAR),
        .a_vec(a_vec), .a_v(beat), .b_vec(b_vec), .b_v(beat), .acc(acc));

    always @(posedge clk) begin
        if (rst) begin
            state <= S_IDLE;
            done <= 1'b0;
            k_left <= 0;
            flush_left <= 0;
            row <= 0;
        end else begin
            done <= 1'b0;
            case (state)
                S_IDLE: if (start) begin
                    k_left <= k_len;
                    state <= S_CLEAR;
                end
                S_CLEAR: begin
                    flush_left <= FLUSH_CYCLES;
                    row <= 0;
                    // k_len = 0 is legal: nothing to load, C is all zeros.
                    state <= (k_left == 0) ? S_AFTER_LOAD : S_LOAD;
                end
                S_LOAD: if (beat) begin
                    k_left <= k_left - 1'b1;
                    if (k_left == 1) state <= S_AFTER_LOAD;
                end
                S_FLUSH: begin
                    flush_left <= flush_left - 1'b1;
                    if (flush_left == 1) state <= S_DRAIN;
                end
                S_DRAIN: if (take) begin
                    if (row == N - 1) begin
                        state <= S_IDLE;
                        done <= 1'b1;
                    end else begin
                        row <= row + 1'b1;
                    end
                end
                default: state <= S_IDLE;
            endcase
        end
    end
endmodule
`default_nettype wire
