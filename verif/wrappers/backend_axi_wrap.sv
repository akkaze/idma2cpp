// 生成型 backend 的 AXI 侧展平 wrapper（配置 rw_axi）。
//
// idma_backend_synth_rw_axi 本身已经把 struct 通道摊平成标量端口，此处再做两件事：
//   1. 固定参数（DataWidth=32 / AddrWidth=32 / AxiIdWidth=1 / UserWidth=1），
//      使 TB 不必重复传 ~20 个参数；
//   2. tie-off 复制路径用不到的可选项（cache/prot/qos/region/lock、EH、compute），
//      只暴露 1D 请求/响应 + AXI AR/R/AW/W/B 四通道。
module backend_axi_wrap #(
  parameter int unsigned DataWidth = 32'd32,
  parameter int unsigned AddrWidth = 32'd32
)(
  input  logic        clk,
  input  logic        rst_n,

  // 1D 传输请求
  input  logic        req_valid,
  output logic        req_ready,
  input  logic [31:0] req_length,
  input  logic [31:0] req_src_addr,
  input  logic [31:0] req_dst_addr,
  input  logic        req_last,

  // 1D 响应
  output logic        rsp_valid,
  input  logic        rsp_ready,
  output logic [1:0]  rsp_cause,
  output logic        rsp_error,
  output logic        rsp_last,

  // AXI 读：AR
  output logic        ar_valid,
  input  logic        ar_ready,
  output logic [31:0] ar_addr,
  output logic [7:0]  ar_len,
  output logic [2:0]  ar_size,
  output logic [1:0]  ar_burst,
  output logic [0:0]  ar_id,
  // AXI 读：R
  input  logic        r_valid,
  output logic        r_ready,
  input  logic [31:0] r_data,
  input  logic [1:0]  r_resp,
  input  logic        r_last,
  input  logic [0:0]  r_id,

  // AXI 写：AW
  output logic        aw_valid,
  input  logic        aw_ready,
  output logic [31:0] aw_addr,
  output logic [7:0]  aw_len,
  output logic [2:0]  aw_size,
  output logic [1:0]  aw_burst,
  output logic [0:0]  aw_id,
  // AXI 写：W
  output logic        w_valid,
  input  logic        w_ready,
  output logic [31:0] w_data,
  output logic [3:0]  w_strb,
  output logic        w_last,
  // AXI 写：B
  input  logic        b_valid,
  output logic        b_ready,
  input  logic [1:0]  b_resp,
  input  logic [0:0]  b_id,

  output logic [7:0]  busy
);
  idma_backend_synth_rw_axi #(
    .DataWidth  ( DataWidth ),
    .AddrWidth  ( AddrWidth ),
    .UserWidth  ( 32'd1     ),
    .AxiIdWidth ( 32'd1     )
  ) dut (
    .clk_i  ( clk   ),
    .rst_ni ( rst_n ),

    .req_valid_i          ( req_valid                   ),
    .req_ready_o          ( req_ready                   ),
    .req_length_i         ( req_length                  ),
    .req_src_addr_i       ( req_src_addr                ),
    .req_dst_addr_i       ( req_dst_addr                ),
    .req_src_protocol_i   ( idma_pkg::AXI               ),
    .req_dst_protocol_i   ( idma_pkg::AXI               ),
    .req_axi_id_i         ( '0                          ),
    .req_src_burst_i      ( axi_pkg::BURST_INCR         ),
    .req_src_cache_i      ( '0                          ),
    .req_src_lock_i       ( 1'b0                        ),
    .req_src_prot_i       ( '0                          ),
    .req_src_qos_i        ( '0                          ),
    .req_src_region_i     ( '0                          ),
    .req_dst_burst_i      ( axi_pkg::BURST_INCR         ),
    .req_dst_cache_i      ( '0                          ),
    .req_dst_lock_i       ( 1'b0                        ),
    .req_dst_prot_i       ( '0                          ),
    .req_dst_qos_i        ( '0                          ),
    .req_dst_region_i     ( '0                          ),
    .req_decouple_aw_i    ( 1'b0                        ),
    .req_decouple_rw_i    ( 1'b0                        ),
    .req_src_max_llen_i   ( '0                          ),
    .req_dst_max_llen_i   ( '0                          ),
    .req_src_reduce_len_i ( 1'b0                        ),
    .req_dst_reduce_len_i ( 1'b0                        ),
    .req_last_i           ( req_last                    ),
    .req_compute_enable_i ( 1'b0                        ),
    .req_compute_op_i     ( idma_pkg::COMPUTE_NONE      ),
    .req_compute_params_i ( '0                          ),
    .req_scale_addr_i     ( '0                          ),

    .rsp_valid_o      ( rsp_valid        ),
    .rsp_ready_i      ( rsp_ready        ),
    .rsp_cause_o      ( rsp_cause        ),
    .rsp_err_type_o   ( /* NC */         ),
    .rsp_burst_addr_o ( /* NC */         ),
    .rsp_error_o      ( rsp_error        ),
    .rsp_last_o       ( rsp_last         ),

    .eh_req_valid_i ( 1'b0   ),
    .eh_req_ready_o ( /* NC */ ),
    .eh_req_i       ( '0     ),

    .axi_ar_id_o     ( ar_id     ),
    .axi_ar_addr_o   ( ar_addr   ),
    .axi_ar_len_o    ( ar_len    ),
    .axi_ar_size_o   ( ar_size   ),
    .axi_ar_burst_o  ( ar_burst  ),
    .axi_ar_lock_o   ( /* NC */  ),
    .axi_ar_cache_o  ( /* NC */  ),
    .axi_ar_prot_o   ( /* NC */  ),
    .axi_ar_qos_o    ( /* NC */  ),
    .axi_ar_region_o ( /* NC */  ),
    .axi_ar_user_o   ( /* NC */  ),
    .axi_ar_valid_o  ( ar_valid  ),
    .axi_ar_ready_i  ( ar_ready  ),

    .axi_r_id_i    ( r_id    ),
    .axi_r_data_i  ( r_data  ),
    .axi_r_resp_i  ( r_resp  ),
    .axi_r_last_i  ( r_last  ),
    .axi_r_user_i  ( '0      ),
    .axi_r_valid_i ( r_valid ),
    .axi_r_ready_o ( r_ready ),

    .axi_aw_id_o     ( aw_id     ),
    .axi_aw_addr_o   ( aw_addr   ),
    .axi_aw_len_o    ( aw_len    ),
    .axi_aw_size_o   ( aw_size   ),
    .axi_aw_burst_o  ( aw_burst  ),
    .axi_aw_lock_o   ( /* NC */  ),
    .axi_aw_cache_o  ( /* NC */  ),
    .axi_aw_prot_o   ( /* NC */  ),
    .axi_aw_qos_o    ( /* NC */  ),
    .axi_aw_region_o ( /* NC */  ),
    .axi_aw_atop_o   ( /* NC */  ),
    .axi_aw_user_o   ( /* NC */  ),
    .axi_aw_valid_o  ( aw_valid  ),
    .axi_aw_ready_i  ( aw_ready  ),

    .axi_w_data_o  ( w_data ),
    .axi_w_strb_o  ( w_strb ),
    .axi_w_last_o  ( w_last ),
    .axi_w_user_o  ( /* NC */ ),
    .axi_w_valid_o ( w_valid ),
    .axi_w_ready_i ( w_ready ),

    .axi_b_id_i    ( b_id    ),
    .axi_b_resp_i  ( b_resp  ),
    .axi_b_user_i  ( '0      ),
    .axi_b_valid_i ( b_valid ),
    .axi_b_ready_o ( b_ready ),

    .idma_busy_o ( busy )
  );
endmodule
