// 固定 cc_fifo 参数：W=16、Depth=8、FallThrough=0（iDMA 使用形态）
// 原始 push/pop 端口（无 valid/ready），TB 用自定循环驱动
module cc_fifo_wrap (
  input  logic        clk,
  input  logic        rst_n,
  input  logic        push,
  input  logic [15:0] in_data,
  input  logic        pop,
  output logic        full_o,
  output logic        empty_o,
  output logic [3:0]  usage_o,
  output logic [15:0] out_data
);
  cc_fifo #(
    .FallThrough(1'b0),
    .DataWidth  (16),
    .Depth      (8),
    .data_t     (logic [15:0])
  ) dut (
    .clk_i  (clk),
    .rst_ni (rst_n),
    .clr_i  (1'b0),
    .flush_i(1'b0),
    .full_o (full_o),
    .empty_o(empty_o),
    .usage_o(usage_o),
    .data_i (in_data),
    .push_i (push),
    .data_o (out_data),
    .pop_i  (pop)
  );
endmodule
