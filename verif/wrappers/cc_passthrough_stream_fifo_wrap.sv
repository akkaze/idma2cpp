// 固定 cc_passthrough_stream_fifo 参数：W=8、Depth=3、SameCycleRW=1
// 与 iDMA dataflow_element 内部 lane 配置一致；端口名对齐 StreamEnv
module cc_passthrough_stream_fifo_wrap (
  input  logic       clk,
  input  logic       rst_n,
  input  logic       in_valid,
  input  logic [7:0] in_data,
  input  logic       out_ready,
  output logic       in_ready,
  output logic       out_valid,
  output logic [7:0] out_data
);
  cc_passthrough_stream_fifo #(
    .Depth      (3),
    .PrintInfo  (1'b0),
    .SameCycleRW(1'b1),
    .data_t     (logic [7:0])
  ) dut (
    .clk_i  (clk),
    .rst_ni (rst_n),
    .clr_i  (1'b0),
    .flush_i(1'b0),
    .data_i (in_data),
    .valid_i(in_valid),
    .ready_o(in_ready),
    .data_o (out_data),
    .valid_o(out_valid),
    .ready_i(out_ready)
  );
endmodule
