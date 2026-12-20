// 固定 cc_stream_fifo 参数：W=16、Depth=4（iDMA error_handler/inst64 使用形态）
// 端口名对齐 StreamEnv：in_valid/in_ready/in_data/out_valid/out_data/out_ready
module cc_stream_fifo_wrap (
  input  logic        clk,
  input  logic        rst_n,
  input  logic        in_valid,
  input  logic [15:0] in_data,
  input  logic        out_ready,
  output logic        in_ready,
  output logic        out_valid,
  output logic [15:0] out_data,
  output logic [2:0]  usage_o
);
  cc_stream_fifo #(
    .FallThrough(1'b0),
    .DataWidth  (16),
    .Depth      (4),
    .data_t     (logic [15:0])
  ) dut (
    .clk_i  (clk),
    .rst_ni (rst_n),
    .clr_i  (1'b0),
    .flush_i(1'b0),
    .usage_o(usage_o),
    .data_i (in_data),
    .valid_i(in_valid),
    .ready_o(in_ready),
    .data_o (out_data),
    .valid_o(out_valid),
    .ready_i(out_ready)
  );
endmodule
