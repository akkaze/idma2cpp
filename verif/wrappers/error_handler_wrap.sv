// 固定 idma_error_handler 参数：MetaFifoDepth=4（addr FIFO 走 stream FIFO 深度 4 分支）
// 类型对齐 idma/typedef.svh 的 FULL_RSP 形态；req/dp_busy 固定为 0（TB 只验响应功能）
module error_handler_wrap (
  input  logic        clk,
  input  logic        rst_n,

  // datapath 响应（读/写）
  input  logic        r_dp_valid_i,
  input  logic [1:0]  r_dp_resp,
  input  logic        r_dp_last,
  input  logic        w_dp_valid_i,
  input  logic [1:0]  w_dp_resp,
  input  logic        w_dp_last,
  input  logic        w_last_burst_i,
  input  logic        w_super_last_i,

  // burst 地址注入（加载地址 FIFO）
  input  logic [31:0] r_addr_i,
  input  logic        r_consume_i,
  input  logic [31:0] w_addr_i,
  input  logic        w_consume_i,

  // 错误处理回复（驱动 FSM 恢复，仅使 RTL 回到 IDLE）
  input  logic        eh_valid_i,
  input  logic        eh_i,

  input  logic        rsp_ready_i,

  output logic        rsp_valid_o,
  output logic        rsp_last,
  output logic        rsp_error,
  output logic [1:0]  rsp_cause,
  output logic [1:0]  rsp_err_type,
  output logic [31:0] rsp_burst_addr
);
  typedef logic [31:0] addr_t;
  typedef logic [0:0]  idma_eh_req_t;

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
    logic [1:0] resp;
    logic       last;
  } dp_rsp_t;

  addr_t     r_addr, w_addr;
  dp_rsp_t   r_dp_rsp, w_dp_rsp;
  idma_rsp_t rsp;

  assign r_dp_rsp.resp = r_dp_resp;
  assign r_dp_rsp.last = r_dp_last;
  assign w_dp_rsp.resp = w_dp_resp;
  assign w_dp_rsp.last = w_dp_last;

  idma_error_handler #(
    .MetaFifoDepth (32'd4),
    .PrintFifoInfo (1'b0),
    .idma_rsp_t    (idma_rsp_t),
    .idma_eh_req_t (idma_eh_req_t),
    .addr_t        (addr_t),
    .r_dp_rsp_t    (dp_rsp_t),
    .w_dp_rsp_t    (dp_rsp_t)
  ) dut (
    .clk_i            (clk),
    .rst_ni           (rst_n),
    .rsp_o            (rsp),
    .rsp_valid_o      (rsp_valid_o),
    .rsp_ready_i      (rsp_ready_i),
    .eh_i             (idma_eh_req_t'(eh_i)),
    .eh_valid_i       (eh_valid_i),
    .eh_ready_o       ( /* 恢复握手细节，顶层事件拍号计入 */ ),
    .req_valid_i      (1'b0),
    .req_ready_i      (1'b0),
    .r_addr_i         (r_addr),
    .r_consume_i      (r_consume_i),
    .w_addr_i         (w_addr),
    .w_consume_i      (w_consume_i),
    .legalizer_flush_o( ),
    .legalizer_kill_o ( ),
    .dp_busy_i        (1'b0),
    .dp_poison_o      ( ),
    .r_dp_rsp_i       (r_dp_rsp),
    .r_dp_valid_i     (r_dp_valid_i),
    .r_dp_ready_o     ( ),
    .w_dp_rsp_i       (w_dp_rsp),
    .w_dp_valid_i     (w_dp_valid_i),
    .w_dp_ready_o     ( ),
    .w_last_burst_i   (w_last_burst_i),
    .w_super_last_i   (w_super_last_i),
    .fsm_busy_o       ( ),
    .cnt_busy_o       ( )
  );

  assign r_addr = r_addr_i;
  assign w_addr = w_addr_i;

  assign rsp_last       = rsp.last;
  assign rsp_error      = rsp.error;
  assign rsp_cause      = rsp.pld.cause;
  assign rsp_err_type   = rsp.pld.err_type;
  assign rsp_burst_addr = rsp.pld.burst_addr;
endmodule
