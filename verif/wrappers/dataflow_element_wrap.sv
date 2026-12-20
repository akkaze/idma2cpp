// 固定 idma_dataflow_element 参数：BufferDepth=3、SameCycleRW=1、RegFlags=0、AheadSlot=0
// StrbWidth=4（gen_stock 分支：每 lane 一个 passthrough FIFO）；ahead_i 固定为 0
module dataflow_element_wrap (
  input  logic        clk,
  input  logic        rst_n,
  input  logic [31:0] in_data,
  input  logic [3:0]  in_valid,
  input  logic [3:0]  out_ready,
  output logic [3:0]  in_ready,
  output logic [3:0]  out_valid,
  output logic [31:0] out_data
);
  typedef logic [7:0] byte_t;
  typedef logic [3:0] strb_t;

  byte_t [3:0] data_in;
  byte_t [3:0] data_out;
  strb_t       valid_in, ready_in, valid_out, ready_out;

  assign data_in[0] = in_data[7:0];
  assign data_in[1] = in_data[15:8];
  assign data_in[2] = in_data[23:16];
  assign data_in[3] = in_data[31:24];

  idma_dataflow_element #(
    .BufferDepth  (3),
    .SameCycleRW  (1'b1),
    .RegFlags     (1'b0),
    .AheadSlot    (1'b0),
    .StrbWidth    (32'd4),
    .PrintFifoInfo(1'b0),
    .strb_t       (strb_t),
    .byte_t       (byte_t)
  ) dut (
    .clk_i  (clk),
    .rst_ni (rst_n),
    .data_i (data_in),
    .valid_i(valid_in),
    .ready_o(ready_out),
    .ahead_i('0),
    .data_o (data_out),
    .valid_o(valid_out),
    .ready_i(ready_in)
  );

  assign valid_in  = in_valid;
  assign in_ready  = ready_out;
  assign out_valid = valid_out;
  assign ready_in  = out_ready;

  assign out_data[7:0]   = data_out[0];
  assign out_data[15:8]  = data_out[1];
  assign out_data[23:16] = data_out[2];
  assign out_data[31:24] = data_out[3];
endmodule
