// 固定 idma_nd_midend 参数：NumDim=3、addr_t=logic[31:0]、RepWidths 全 32
// 端口展平：nd_req 拆成 base + 2 维 (reps/strides)；burst_req 拆成 addr/length/last
module nd_midend_wrap (
  input  logic        clk,
  input  logic        rst_n,

  // ND 请求（展平）
  input  logic [31:0] src_addr,
  input  logic [31:0] dst_addr,
  input  logic [31:0] scale_addr,
  input  logic [31:0] length,
  input  logic [31:0] reps_0,
  input  logic [31:0] src_strides_0,
  input  logic [31:0] dst_strides_0,
  input  logic [31:0] scale_strides_0,
  input  logic [31:0] reps_1,
  input  logic [31:0] src_strides_1,
  input  logic [31:0] dst_strides_1,
  input  logic [31:0] scale_strides_1,
  input  logic        nd_req_valid_i,
  input  logic        nd_rsp_ready_i,
  input  logic        burst_req_ready_i,

  // 1D burst 输出（展平）
  output logic [31:0] burst_src_addr,
  output logic [31:0] burst_dst_addr,
  output logic [31:0] burst_scale_addr,
  output logic [31:0] burst_length,
  output logic        burst_last,
  output logic        burst_req_valid_o,
  output logic        nd_req_ready_o,

  // ND 响应（全零传输错误响应）
  output logic        nd_rsp_valid_o,
  output logic [1:0]  nd_rsp_err_type,
  output logic        nd_rsp_error,
  output logic        busy_o
);
  typedef logic [31:0] addr_t;

  typedef struct packed {
    logic [31:0] src_strides;
    logic [31:0] dst_strides;
    logic [31:0] scale_strides;
    logic [31:0] reps;
  } d_req_t;

  typedef struct packed {
    logic last;
  } burst_opt_t;

  typedef struct packed {
    logic [31:0] length;
    addr_t       src_addr;
    addr_t       dst_addr;
    addr_t       scale_addr;
    burst_opt_t  opt;
  } idma_req_t;

  typedef struct packed {
    logic [1:0]  cause;
    logic [1:0]  err_type;
    logic [31:0] burst_addr;
  } err_payload_t;

  typedef struct packed {
    logic         last;
    logic         error;
    err_payload_t pld;
  } idma_rsp_t;

  typedef struct packed {
    idma_req_t    burst_req;
    d_req_t [1:0] d_req;
  } idma_nd_req_t;

  idma_nd_req_t nd_req;
  idma_req_t    burst_req;
  idma_rsp_t    burst_rsp, nd_rsp;

  always_comb begin
    nd_req.burst_req.length     = length;
    nd_req.burst_req.src_addr   = src_addr;
    nd_req.burst_req.dst_addr   = dst_addr;
    nd_req.burst_req.scale_addr = scale_addr;
    nd_req.burst_req.opt.last   = 1'b0;
    nd_req.d_req[0].reps          = reps_0;
    nd_req.d_req[0].src_strides   = src_strides_0;
    nd_req.d_req[0].dst_strides   = dst_strides_0;
    nd_req.d_req[0].scale_strides = scale_strides_0;
    nd_req.d_req[1].reps          = reps_1;
    nd_req.d_req[1].src_strides   = src_strides_1;
    nd_req.d_req[1].dst_strides   = dst_strides_1;
    nd_req.d_req[1].scale_strides = scale_strides_1;
    burst_rsp = '0;
  end

  idma_nd_midend #(
    .NumDim       (32'd3),
    .addr_t       (addr_t),
    .idma_req_t   (idma_req_t),
    .idma_rsp_t   (idma_rsp_t),
    .idma_nd_req_t(idma_nd_req_t),
    .RepWidths    ('{default: 32'd32})
  ) dut (
    .clk_i             (clk),
    .rst_ni            (rst_n),
    .nd_req_i          (nd_req),
    .nd_req_valid_i    (nd_req_valid_i),
    .nd_req_ready_o    (nd_req_ready_o),
    .nd_rsp_o          (nd_rsp),
    .nd_rsp_valid_o    (nd_rsp_valid_o),
    .nd_rsp_ready_i    (nd_rsp_ready_i),
    .burst_req_o       (burst_req),
    .burst_req_valid_o (burst_req_valid_o),
    .burst_req_ready_i (burst_req_ready_i),
    .burst_rsp_i       (burst_rsp),
    .burst_rsp_valid_i (1'b0),
    .burst_rsp_ready_o ( ),
    .busy_o            (busy_o)
  );

  assign burst_src_addr   = burst_req.src_addr;
  assign burst_dst_addr   = burst_req.dst_addr;
  assign burst_scale_addr = burst_req.scale_addr;
  assign burst_length     = burst_req.length;
  assign burst_last       = burst_req.opt.last;
  assign nd_rsp_err_type  = nd_rsp.pld.err_type;
  assign nd_rsp_error     = nd_rsp.error;
endmodule
