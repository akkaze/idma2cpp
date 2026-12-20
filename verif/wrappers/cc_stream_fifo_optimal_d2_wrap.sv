// 固定 cc_stream_fifo_optimal_wrap 参数：Depth=2（spill register 分支）
// Depth>2 分支由 cc_stream_fifo TB 与 error_handler（MetaFifoDepth=4）覆盖；端口名对齐 StreamEnv
module cc_stream_fifo_optimal_d2_wrap (
  input  logic        clk,
  input  logic        rst_n,
  input  logic        in_valid,
  input  logic [31:0] in_data,
  input  logic        out_ready,
  output logic        in_ready,
  output logic        out_valid,
  output logic [31:0] out_data
);
  cc_stream_fifo_optimal_wrap #(
    .Depth    (2),
    .data_t   (logic [31:0]),
    .PrintInfo(1'b0)
  ) dut (
    .clk_i  (clk),
    .rst_ni (rst_n),
    .clr_i  (1'b0),
    .flush_i(1'b0),
    .usage_o( /* spill 分支不支持 usage */ ),
    .data_i (in_data),
    .valid_i(in_valid),
    .ready_o(in_ready),
    .data_o (out_data),
    .valid_o(out_valid),
    .ready_i(out_ready)
  );
endmodule
