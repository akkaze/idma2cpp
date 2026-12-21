// idma_inst64_top E2E wrapper：固定 AXI-only、单通道、32-bit AXI。
// 展平 accelerator bus 与 AXI 关键通道；OBI/addr_map 在 EnableTcdmObi=0 下不使用。
// 用于前端 Xdma 指令 -> ND midend -> backend -> AXI 的端到端对拍。
`include "axi/typedef.svh"
`include "idma/typedef.svh"

module inst64_top_wrap (
  input  logic        clk,
  input  logic        rst_n,

  // Snitch accelerator bus
  input  logic [31:0] acc_req_id,
  input  logic [31:0] acc_req_data_op,
  input  logic [63:0] acc_req_data_arga,
  input  logic [63:0] acc_req_data_argb,
  input  logic        acc_req_valid,
  output logic        acc_req_ready,
  output logic [31:0] acc_res_id,
  output logic [63:0] acc_res_data,
  output logic        acc_res_error,
  output logic        acc_res_valid,
  input  logic        acc_res_ready,

  output logic        busy,

  // AXI4 master（只暴露 C++ 从端需要的字段）
  output logic        aw_valid,
  output logic [63:0] aw_addr,
  output logic [7:0]  aw_len,
  output logic [2:0]  aw_size,
  output logic [2:0]  aw_id,
  input  logic        aw_ready,

  output logic        w_valid,
  output logic [31:0] w_data,
  output logic [3:0]  w_strb,
  output logic        w_last,
  input  logic        w_ready,

  input  logic        b_valid,
  input  logic [2:0]  b_id,
  output logic        b_ready,

  output logic        ar_valid,
  output logic [63:0] ar_addr,
  output logic [7:0]  ar_len,
  output logic [2:0]  ar_size,
  output logic [2:0]  ar_id,
  input  logic        ar_ready,

  input  logic        r_valid,
  input  logic [31:0] r_data,
  input  logic [2:0]  r_id,
  input  logic        r_last,
  output logic        r_ready
);
  localparam int unsigned AxiDataWidth  = 32;
  localparam int unsigned AxiAddrWidth  = 64;
  localparam int unsigned AxiUserWidth  = 1;
  localparam int unsigned AxiIdWidth    = 3;
  localparam int unsigned StrbWidth     = AxiDataWidth / 8;

  typedef logic [AxiAddrWidth-1:0] addr_t;
  typedef logic [AxiDataWidth-1:0] data_t;
  typedef logic [StrbWidth-1:0]    strb_t;
  typedef logic [AxiUserWidth-1:0] user_t;
  typedef logic [AxiIdWidth-1:0]   id_t;

  `AXI_TYPEDEF_ALL_CT(axi, axi_req_t, axi_rsp_t, addr_t, id_t, data_t, strb_t, user_t)

  typedef struct packed {
    logic [31:0] id;
    logic [31:0] data_op;
    logic [63:0] data_arga;
    logic [63:0] data_argb;
  } acc_req_t;

  typedef struct packed {
    logic [31:0] id;
    logic [63:0] data;
    logic        error;
  } acc_res_t;

  `IDMA_TYPEDEF_EVENTS_T(dma_events_t, AxiDataWidth)

  acc_req_t    acc_req;
  acc_res_t    acc_res;
  axi_req_t    axi_req;
  axi_rsp_t    axi_rsp;
  dma_events_t events;

  assign acc_req.id        = acc_req_id;
  assign acc_req.data_op   = acc_req_data_op;
  assign acc_req.data_arga = acc_req_data_arga;
  assign acc_req.data_argb = acc_req_data_argb;

  assign acc_res_id    = acc_res.id;
  assign acc_res_data  = acc_res.data;
  assign acc_res_error = acc_res.error;

  // AXI response: success responses, IDs tied to 0 (single channel, ID 0).
  assign axi_rsp.aw_ready = aw_ready;
  assign axi_rsp.w_ready  = w_ready;
  assign axi_rsp.ar_ready = ar_ready;
  assign axi_rsp.b_valid  = b_valid;
  assign axi_rsp.b.id     = b_id;
  assign axi_rsp.b.resp   = axi_pkg::RESP_OKAY;
  assign axi_rsp.b.user   = '0;
  assign axi_rsp.r_valid  = r_valid;
  assign axi_rsp.r.id     = r_id;
  assign axi_rsp.r.data   = r_data;
  assign axi_rsp.r.resp   = axi_pkg::RESP_OKAY;
  assign axi_rsp.r.last   = r_last;
  assign axi_rsp.r.user   = '0;

  assign aw_valid = axi_req.aw_valid;
  assign aw_addr  = axi_req.aw.addr;
  assign aw_len   = axi_req.aw.len;
  assign aw_size  = axi_req.aw.size;
  assign aw_id    = axi_req.aw.id;

  assign w_valid  = axi_req.w_valid;
  assign w_data   = axi_req.w.data;
  assign w_strb   = axi_req.w.strb;
  assign w_last   = axi_req.w.last;

  assign b_ready  = axi_req.b_ready;

  assign ar_valid = axi_req.ar_valid;
  assign ar_addr  = axi_req.ar.addr;
  assign ar_len   = axi_req.ar.len;
  assign ar_size  = axi_req.ar.size;
  assign ar_id    = axi_req.ar.id;

  assign r_ready  = axi_req.r_ready;

  idma_inst64_top #(
    .AxiDataWidth    ( AxiDataWidth  ),
    .AxiAddrWidth    ( AxiAddrWidth  ),
    .AxiUserWidth    ( AxiUserWidth  ),
    .AxiIdWidth      ( AxiIdWidth    ),
    .NumAxInFlight   ( 2             ),
    .DMAReqFifoDepth ( 3             ),
    .NumChannels     ( 1             ),
    .NumAddrRules    ( 1             ),
    .EnableTcdmObi   ( 1'b0          ),
    .DMATracing      ( 1'b0          ),
    .EnableCompute   ( 1'b0          ),
    .axi_ar_chan_t   ( axi_ar_chan_t ),
    .axi_aw_chan_t   ( axi_aw_chan_t ),
    .axi_req_t       ( axi_req_t     ),
    .axi_res_t       ( axi_rsp_t     ),
    .init_req_chan_t ( logic         ),
    .init_rsp_chan_t ( logic         ),
    .init_req_t      ( logic         ),
    .init_rsp_t      ( logic         ),
    .obi_a_chan_t    ( logic         ),
    .obi_r_chan_t    ( logic         ),
    .obi_req_t       ( logic         ),
    .obi_res_t       ( logic         ),
    .acc_req_t       ( acc_req_t     ),
    .acc_res_t       ( acc_res_t     ),
    .dma_events_t    ( dma_events_t  ),
    .addr_rule_t     ( axi_pkg::xbar_rule_64_t )
  ) dut (
    .clk_i           ( clk                  ),
    .rst_ni          ( rst_n                ),
    .axi_req_o       ( axi_req              ),
    .axi_res_i       ( axi_rsp              ),
    .obi_req_o       (                      ),
    .obi_res_i       ( '0                   ),
    .busy_o          ( busy                 ),
    .acc_req_i       ( acc_req              ),
    .acc_req_valid_i ( acc_req_valid        ),
    .acc_req_ready_o ( acc_req_ready        ),
    .acc_res_o       ( acc_res              ),
    .acc_res_valid_o ( acc_res_valid        ),
    .acc_res_ready_i ( acc_res_ready        ),
    .hart_id_i       ( 32'h0                ),
    .events_o        ( events               ),
    .addr_map_i      ( '0                   )
  );

endmodule
