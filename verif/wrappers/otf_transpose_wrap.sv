// 固定 idma_otf_transpose 参数：StrbWidth=8、DimWidth=12、FullDuplex=1
// 端口展平：data_i/o 展平为 64 位，strb_o 展平为 8 位
module otf_transpose_wrap (
  input  logic        clk,
  input  logic        rst_n,
  input  logic        clear_i,

  input  logic [1:0]  transp_mode_i,
  input  logic [11:0] tensor_size_m_i,
  input  logic [11:0] tensor_size_n_i,

  input  logic [63:0] data_i,
  input  logic        valid_i,
  output logic        ready_o,

  output logic [63:0] data_o,
  output logic [7:0]  strb_o,
  output logic        valid_o,
  input  logic        ready_i
);
  typedef logic [7:0] byte_t;

  byte_t [7:0] data_in;
  byte_t [7:0] data_out;

  genvar b;
  for (b = 0; b < 8; b++) begin : gen_data_in
    assign data_in[b] = data_i[8*b+7:8*b];
  end

  idma_otf_transpose #(
    .StrbWidth  ( 32'd8  ),
    .DimWidth   ( 32'd12 ),
    .FullDuplex ( 1'b1   )
  ) dut (
    .clk_i           ( clk             ),
    .rst_ni          ( rst_n           ),
    .clear_i         ( clear_i         ),
    .transp_mode_i   ( transp_mode_i   ),
    .tensor_size_m_i ( tensor_size_m_i ),
    .tensor_size_n_i ( tensor_size_n_i ),
    .data_i          ( data_in         ),
    .valid_i         ( valid_i         ),
    .ready_o         ( ready_o         ),
    .data_o          ( data_out        ),
    .strb_o          ( strb_o          ),
    .valid_o         ( valid_o         ),
    .ready_i         ( ready_i         )
  );

  genvar o;
  for (o = 0; o < 8; o++) begin : gen_data_out
    assign data_o[8*o+7:8*o] = data_out[o];
  end
endmodule
