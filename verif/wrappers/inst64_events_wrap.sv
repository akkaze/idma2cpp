// idma_inst64_events 端口展平 wrapper（DataWidth=32、EnableObi=1）
// 只暴露事件逻辑实际使用的 AXI/OBI 字段，其余通道字段在内部构造最小 struct。
`include "idma/typedef.svh"

module inst64_events_wrap #(
  parameter int unsigned DataWidth = 32
)(
  // AXI 请求侧
  input  logic                    aw_valid_i,
  input  logic [7:0]              aw_len_i,
  input  logic [2:0]              aw_size_i,
  input  logic                    ar_valid_i,
  input  logic [7:0]              ar_len_i,
  input  logic [2:0]              ar_size_i,
  input  logic                    r_ready_i,
  input  logic                    w_valid_i,
  input  logic [DataWidth/8-1:0]  w_strb_i,
  input  logic                    b_ready_i,

  // AXI 响应侧
  input  logic                    aw_ready_i,
  input  logic                    ar_ready_i,
  input  logic                    r_valid_i,
  input  logic                    w_ready_i,
  input  logic                    b_valid_i,

  // OBI
  input  logic                    obi_req_i,
  input  logic                    obi_we_i,
  input  logic                    obi_gnt_i,

  // busy
  input  logic                    busy_i,

  // dma_events_t
  output logic                    aw_valid_o,
  output logic                    aw_ready_o,
  output logic                    aw_done_o,
  output logic                    aw_stall_o,
  output logic [7:0]              aw_len_o,
  output logic [2:0]              aw_size_o,
  output logic                    ar_valid_o,
  output logic                    ar_ready_o,
  output logic                    ar_done_o,
  output logic                    ar_stall_o,
  output logic [7:0]              ar_len_o,
  output logic [2:0]              ar_size_o,
  output logic                    r_valid_o,
  output logic                    r_ready_o,
  output logic                    r_done_o,
  output logic                    r_bw_o,
  output logic                    r_stall_o,
  output logic                    buf_r_stall_o,
  output logic                    w_valid_o,
  output logic                    w_ready_o,
  output logic                    w_done_o,
  output logic                    w_stall_o,
  output logic                    buf_w_stall_o,
  output logic [$clog2(DataWidth/8):0] num_bytes_written_o,
  output logic                    b_valid_o,
  output logic                    b_ready_o,
  output logic                    b_done_o,
  output logic                    obi_wr_req_o,
  output logic                    obi_rd_req_o,
  output logic                    dma_busy_o
);
  localparam int unsigned StrbWidth = DataWidth / 8;

  // 最小 AXI 结构：只包含 idma_inst64_events 实际引用的成员
  typedef struct packed {
    logic [7:0] len;
    logic [2:0] size;
  } aw_chan_min_t;
  typedef struct packed {
    logic [7:0] len;
    logic [2:0] size;
  } ar_chan_min_t;
  typedef struct packed {
    logic [StrbWidth-1:0] strb;
  } w_chan_min_t;
  typedef struct packed {
    logic        aw_valid;
    aw_chan_min_t aw;
    logic        ar_valid;
    ar_chan_min_t ar;
    logic        r_ready;
    logic        w_valid;
    w_chan_min_t w;
    logic        b_ready;
  } axi_req_min_t;

  typedef struct packed {
    logic aw_ready;
    logic ar_ready;
    logic r_valid;
    logic w_ready;
    logic b_valid;
  } axi_rsp_min_t;

  typedef struct packed {
    logic we;
  } obi_a_chan_min_t;
  typedef struct packed {
    logic             req;
    obi_a_chan_min_t a;
  } obi_req_min_t;
  typedef struct packed {
    logic gnt;
  } obi_rsp_min_t;

  `IDMA_TYPEDEF_EVENTS_T(dma_events_t, DataWidth)

  axi_req_min_t axi_req;
  axi_rsp_min_t axi_rsp;
  obi_req_min_t obi_req;
  obi_rsp_min_t obi_rsp;
  dma_events_t  events;

  assign axi_req.aw_valid = aw_valid_i;
  assign axi_req.aw.len   = aw_len_i;
  assign axi_req.aw.size  = aw_size_i;
  assign axi_req.ar_valid = ar_valid_i;
  assign axi_req.ar.len   = ar_len_i;
  assign axi_req.ar.size  = ar_size_i;
  assign axi_req.r_ready  = r_ready_i;
  assign axi_req.w_valid  = w_valid_i;
  assign axi_req.w.strb   = w_strb_i;
  assign axi_req.b_ready  = b_ready_i;

  assign axi_rsp.aw_ready = aw_ready_i;
  assign axi_rsp.ar_ready = ar_ready_i;
  assign axi_rsp.r_valid  = r_valid_i;
  assign axi_rsp.w_ready  = w_ready_i;
  assign axi_rsp.b_valid  = b_valid_i;

  assign obi_req.req = obi_req_i;
  assign obi_req.a.we = obi_we_i;
  assign obi_rsp.gnt = obi_gnt_i;

  idma_inst64_events #(
    .DataWidth    ( DataWidth      ),
    .EnableObi    ( 1'b1           ),
    .axi_req_t    ( axi_req_min_t  ),
    .axi_res_t    ( axi_rsp_min_t  ),
    .obi_req_t    ( obi_req_min_t  ),
    .obi_res_t    ( obi_rsp_min_t  ),
    .dma_events_t ( dma_events_t   )
  ) dut (
    .clk_i        ( 1'b0    ),
    .rst_ni       ( 1'b1    ),
    .axi_req_i    ( axi_req  ),
    .axi_rsp_i    ( axi_rsp  ),
    .obi_req_i    ( obi_req  ),
    .obi_res_i    ( obi_rsp  ),
    .busy_i       ( busy_i   ),
    .events_o     ( events   )
  );

  // clk/rst 在纯组合模块中未使用

  assign aw_valid_o = events.aw_valid;
  assign aw_ready_o = events.aw_ready;
  assign aw_done_o  = events.aw_done;
  assign aw_stall_o = events.aw_stall;
  assign aw_len_o   = events.aw_len;
  assign aw_size_o  = events.aw_size;
  assign ar_valid_o = events.ar_valid;
  assign ar_ready_o = events.ar_ready;
  assign ar_done_o  = events.ar_done;
  assign ar_stall_o = events.ar_stall;
  assign ar_len_o   = events.ar_len;
  assign ar_size_o  = events.ar_size;
  assign r_valid_o  = events.r_valid;
  assign r_ready_o  = events.r_ready;
  assign r_done_o   = events.r_done;
  assign r_bw_o     = events.r_bw;
  assign r_stall_o  = events.r_stall;
  assign buf_r_stall_o = events.buf_r_stall;
  assign w_valid_o  = events.w_valid;
  assign w_ready_o  = events.w_ready;
  assign w_done_o   = events.w_done;
  assign w_stall_o  = events.w_stall;
  assign buf_w_stall_o = events.buf_w_stall;
  assign num_bytes_written_o = events.num_bytes_written;
  assign b_valid_o  = events.b_valid;
  assign b_ready_o  = events.b_ready;
  assign b_done_o   = events.b_done;
  assign obi_wr_req_o = events.obi_wr_req;
  assign obi_rd_req_o = events.obi_rd_req;
  assign dma_busy_o   = events.dma_busy;

endmodule
