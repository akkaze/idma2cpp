// 固定 idma_rt_midend 参数：NumEvents=5、EventCntWidth=32、NumOutstanding=4
// addr_t=logic[31:0]、NumDim=2
// 端口展平：事件参数展平为数组；ND 请求展平为 base + 1 维
module rt_midend_wrap (
  input  logic        clk,
  input  logic        rst_n,

  // 事件参数（5 个事件）
  input  logic [31:0] event_counts_0, event_counts_1, event_counts_2, event_counts_3, event_counts_4,
  input  logic [31:0] src_addr_0, src_addr_1, src_addr_2, src_addr_3, src_addr_4,
  input  logic [31:0] dst_addr_0, dst_addr_1, dst_addr_2, dst_addr_3, dst_addr_4,
  input  logic [31:0] length_0, length_1, length_2, length_3, length_4,
  input  logic [31:0] src_1d_stride_0, src_1d_stride_1, src_1d_stride_2, src_1d_stride_3, src_1d_stride_4,
  input  logic [31:0] dst_1d_stride_0, dst_1d_stride_1, dst_1d_stride_2, dst_1d_stride_3, dst_1d_stride_4,
  input  logic [31:0] num_1d_reps_0, num_1d_reps_1, num_1d_reps_2, num_1d_reps_3, num_1d_reps_4,
  input  logic [4:0]  event_ena,

  // 下游 ND 请求输出
  output logic [31:0] nd_src_addr, nd_dst_addr, nd_length,
  output logic [31:0] nd_reps_0, nd_src_strides_0, nd_dst_strides_0,
  output logic        nd_req_valid_o,
  input  logic        nd_req_ready_i,

  // bypass ND 请求输入
  input  logic [31:0] byp_src_addr, byp_dst_addr, byp_length,
  input  logic [31:0] byp_reps_0, byp_src_strides_0, byp_dst_strides_0,
  input  logic        byp_req_valid_i,
  output logic        byp_req_ready_o,

  // 响应
  input  logic        burst_rsp_valid_i,
  output logic        burst_rsp_ready_o,
  output logic        bypass_rsp_valid_o,
  input  logic        bypass_rsp_ready_i
);
  typedef logic [31:0] addr_t;
  typedef logic [31:0] reps_t;
  typedef logic [31:0] strides_t;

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
    idma_req_t   burst_req;
    d_req_t [1:0] d_req;
  } idma_nd_req_t;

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

  addr_t      [4:0] event_counts;
  addr_t      [4:0] src_addr, dst_addr, length;
  strides_t   [4:0] src_1d_stride, dst_1d_stride;
  reps_t      [4:0] num_1d_reps;

  idma_nd_req_t nd_req_o, byp_req_i;
  idma_rsp_t    burst_rsp_i, burst_rsp_o;

  always_comb begin
    event_counts = {event_counts_4, event_counts_3, event_counts_2, event_counts_1, event_counts_0};
    src_addr     = {src_addr_4, src_addr_3, src_addr_2, src_addr_1, src_addr_0};
    dst_addr     = {dst_addr_4, dst_addr_3, dst_addr_2, dst_addr_1, dst_addr_0};
    length       = {length_4, length_3, length_2, length_1, length_0};
    src_1d_stride = {src_1d_stride_4, src_1d_stride_3, src_1d_stride_2, src_1d_stride_1, src_1d_stride_0};
    dst_1d_stride = {dst_1d_stride_4, dst_1d_stride_3, dst_1d_stride_2, dst_1d_stride_1, dst_1d_stride_0};
    num_1d_reps  = {num_1d_reps_4, num_1d_reps_3, num_1d_reps_2, num_1d_reps_1, num_1d_reps_0};

    byp_req_i.burst_req.length     = byp_length;
    byp_req_i.burst_req.src_addr   = byp_src_addr;
    byp_req_i.burst_req.dst_addr   = byp_dst_addr;
    byp_req_i.burst_req.scale_addr = '0;
    byp_req_i.burst_req.opt.last   = 1'b0;
    byp_req_i.d_req[0].reps          = byp_reps_0;
    byp_req_i.d_req[0].src_strides   = byp_src_strides_0;
    byp_req_i.d_req[0].dst_strides   = byp_dst_strides_0;
    byp_req_i.d_req[0].scale_strides = '0;
    byp_req_i.d_req[1].reps          = byp_reps_0;
    byp_req_i.d_req[1].src_strides   = byp_src_strides_0;
    byp_req_i.d_req[1].dst_strides   = byp_dst_strides_0;
    byp_req_i.d_req[1].scale_strides = '0;

    burst_rsp_i = '0;
  end

  idma_rt_midend #(
    .NumEvents      ( 32'd5  ),
    .EventCntWidth  ( 32'd32 ),
    .NumOutstanding ( 32'd4  ),
    .addr_t         ( addr_t ),
    .idma_nd_req_t  ( idma_nd_req_t ),
    .idma_rsp_t     ( idma_rsp_t )
  ) dut (
    .clk_i             ( clk              ),
    .rst_ni            ( rst_n            ),
    .event_counts_i    ( event_counts     ),
    .src_addr_i        ( src_addr         ),
    .dst_addr_i        ( dst_addr         ),
    .length_i          ( length           ),
    .src_1d_stride_i   ( src_1d_stride    ),
    .dst_1d_stride_i   ( dst_1d_stride    ),
    .num_1d_reps_i     ( num_1d_reps      ),
    .src_2d_stride_i   ( '0               ),
    .dst_2d_stride_i   ( '0               ),
    .num_2d_reps_i     ( '0               ),
    .event_ena_i       ( event_ena        ),
    .event_counts_o    (                  ),
    .nd_req_o          ( nd_req_o         ),
    .nd_req_valid_o    ( nd_req_valid_o   ),
    .nd_req_ready_i    ( nd_req_ready_i   ),
    .burst_rsp_i       ( burst_rsp_i      ),
    .burst_rsp_valid_i ( burst_rsp_valid_i ),
    .burst_rsp_ready_o ( burst_rsp_ready_o ),
    .nd_req_i          ( byp_req_i        ),
    .nd_req_valid_i    ( byp_req_valid_i  ),
    .nd_req_ready_o    ( byp_req_ready_o  ),
    .burst_rsp_o       ( burst_rsp_o      ),
    .burst_rsp_valid_o ( bypass_rsp_valid_o ),
    .burst_rsp_ready_i ( bypass_rsp_ready_i )
  );

  assign nd_src_addr     = nd_req_o.burst_req.src_addr;
  assign nd_dst_addr     = nd_req_o.burst_req.dst_addr;
  assign nd_length       = nd_req_o.burst_req.length;
  assign nd_reps_0       = nd_req_o.d_req[0].reps;
  assign nd_src_strides_0 = nd_req_o.d_req[0].src_strides;
  assign nd_dst_strides_0 = nd_req_o.d_req[0].dst_strides;
endmodule
