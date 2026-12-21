// 固定 idma_otf_compute 参数：StrbWidth=8、ComputeEnable.transpose=1、其余=0
// 简化端口：只暴露转置路径（data_i → data_o/strb_o），MX 路径接地
module otf_compute_wrap (
  input  logic        clk,
  input  logic        rst_n,

  // compute config
  input  logic        cfg_enable,
  input  logic [2:0]  cfg_op,
  input  logic [1:0]  cfg_transp_mode,
  input  logic [11:0] cfg_tensor_m,
  input  logic [11:0] cfg_tensor_n,
  input  logic        cfg_valid_i,
  output logic        active_o,

  // 转置输入
  input  logic [63:0] data_i,
  input  logic        valid_i,
  output logic        in_ready_o,

  // 转置输出
  output logic [63:0] data_o,
  output logic [7:0]  strb_o,
  output logic        beat_valid_o,
  input  logic        beat_ready_i,
  output logic [7:0]  lane_valid_o
);
  typedef logic [7:0] byte_t;
  byte_t [7:0] data_in, data_out;

  genvar b;
  for (b = 0; b < 8; b++) begin : gen_data_in
    assign data_in[b] = data_i[8*b+7:8*b];
  end

  idma_pkg::compute_options_t compute_i;
  always_comb begin
    compute_i = '0;
    compute_i.enable = cfg_enable;
    compute_i.op = idma_pkg::compute_op_e'(cfg_op);
    compute_i.params.transpose.mode = cfg_transp_mode;
    compute_i.params.transpose.tensor_m = cfg_tensor_m;
    compute_i.params.transpose.tensor_n = cfg_tensor_n;
  end

  idma_otf_compute #(
    .StrbWidth     ( 32'd8 ),
    .ComputeEnable ( '{transpose: 1'b1, default: '0} ),
    .ComputeTuning ( '{transpose_full_duplex: 1'b1, default: '1} ),
    .BufferDepth   ( 32'd3 ),
    .InReg         ( 1'b0  )
  ) dut (
    .clk_i          ( clk             ),
    .rst_ni         ( rst_n           ),
    .compute_i      ( compute_i       ),
    .cfg_valid_i    ( cfg_valid_i     ),
    .active_o       ( active_o        ),
    .data_i         ( data_in         ),
    .valid_i        ( valid_i         ),
    .in_ready_o     ( in_ready_o      ),
    .data_o         ( data_out        ),
    .strb_o         ( strb_o          ),
    .beat_valid_o   ( beat_valid_o    ),
    .beat_ready_i   ( beat_ready_i    ),
    .lane_valid_o   ( lane_valid_o    ),
    .mx_data_i      ( '0              ),
    .mx_tag_i       ( '0              ),
    .mx_push_i      ( 1'b0            ),
    .mx_ready_o     (                 ),
    .w_data_i       ( '0              ),
    .w_valid_i      ( '0              ),
    .w_mask_i       ( '0              ),
    .w_data_o       (                 ),
    .w_valid_o      (                 ),
    .w_mask_o       (                 ),
    .w_mx_o         (                 ),
    .w_ready_i      ( 1'b1            ),
    .busy_o         (                 )
  );

  genvar o;
  for (o = 0; o < 8; o++) begin : gen_data_out
    assign data_o[8*o+7:8*o] = data_out[o];
  end
endmodule
