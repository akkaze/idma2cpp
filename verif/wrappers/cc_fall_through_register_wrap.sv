// 固定 cc_fall_through_register 参数：W=32（iDMA channel_coupler 使用形态）
// 端口名对齐 StreamEnv
module cc_fall_through_register_wrap (
  input  logic        clk,
  input  logic        rst_n,
  input  logic        in_valid,
  input  logic [31:0] in_data,
  input  logic        out_ready,
  output logic        in_ready,
  output logic        out_valid,
  output logic [31:0] out_data
);
  cc_fall_through_register #(
    .data_t(logic [31:0])
  ) dut (
    .clk_i  (clk),
    .rst_ni (rst_n),
    .clr_i  (1'b0),
    .valid_i(in_valid),
    .ready_o(in_ready),
    .data_i (in_data),
    .valid_o(out_valid),
    .ready_i(out_ready),
    .data_o (out_data)
  );
endmodule
