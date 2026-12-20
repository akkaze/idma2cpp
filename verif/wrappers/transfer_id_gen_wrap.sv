// 固定 IdWidth=4，便于覆盖计数器回绕
module transfer_id_gen_wrap (
  input  logic       clk,
  input  logic       rst_n,
  input  logic       issue,
  input  logic       retire,
  output logic [3:0] next_o,
  output logic [3:0] completed_o
);
  idma_transfer_id_gen #(
    .IdWidth (4)
  ) dut (
    .clk_i       (clk),
    .rst_ni      (rst_n),
    .issue_i     (issue),
    .retire_i    (retire),
    .next_o      (next_o),
    .completed_o (completed_o)
  );
endmodule
