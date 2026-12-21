// 固定 idma_channel_coupler 参数：NumAxInFlight=2、AddrWidth=32、UserWidth=1、AxiIdWidth=1
// AW 通道简化为 {id, addr, len, size, burst}（数据直通，验证握手时序与 credit 逻辑）
module channel_coupler_wrap (
  input  logic        clk,
  input  logic        rst_n,

  // W 通道信号
  input  logic        w_req_valid_i,
  input  logic        w_req_ready_i,
  input  logic        w_req_first_i,
  input  logic        w_decouple_aw_i,

  // AW 入队
  input  logic [31:0] aw_addr_i,
  input  logic        aw_decouple_aw_i,
  input  logic        aw_valid_i,
  output logic        aw_ready_o,

  // AW 出队（下游）
  output logic [31:0] aw_addr_o,
  output logic        aw_valid_o,
  input  logic        aw_ready_i,

  output logic        busy_o
);
  typedef logic [31:0] addr_t;
  typedef logic [0:0]  id_t;
  typedef logic [0:0]  user_t;

  typedef struct packed {
    id_t             id;
    addr_t           addr;
    axi_pkg::len_t   len;
    axi_pkg::size_t  size;
    axi_pkg::burst_t burst;
    logic            lock;
    axi_pkg::cache_t cache;
    axi_pkg::prot_t  prot;
    axi_pkg::qos_t   qos;
    axi_pkg::region_t region;
    axi_pkg::atop_t  atop;
    user_t           user;
  } axi_aw_chan_t;

  axi_aw_chan_t aw_req_i, aw_req_o;

  always_comb begin
    aw_req_i       = '0;
    aw_req_i.addr  = aw_addr_i;
  end

  idma_channel_coupler #(
    .NumAxInFlight ( 32'd2       ),
    .AddrWidth     ( 32'd32      ),
    .UserWidth     ( 32'd1       ),
    .AxiIdWidth    ( 32'd1       ),
    .PrintFifoInfo ( 1'b0        ),
    .axi_aw_chan_t ( axi_aw_chan_t )
  ) dut (
    .clk_i            ( clk              ),
    .rst_ni           ( rst_n            ),
    .w_req_valid_i    ( w_req_valid_i    ),
    .w_req_ready_i    ( w_req_ready_i    ),
    .w_req_first_i    ( w_req_first_i    ),
    .w_decouple_aw_i  ( w_decouple_aw_i  ),
    .aw_decouple_aw_i ( aw_decouple_aw_i ),
    .aw_req_i         ( aw_req_i         ),
    .aw_valid_i       ( aw_valid_i       ),
    .aw_ready_o       ( aw_ready_o       ),
    .aw_req_o         ( aw_req_o         ),
    .aw_valid_o       ( aw_valid_o       ),
    .aw_ready_i       ( aw_ready_i       ),
    .busy_o           ( busy_o           )
  );

  assign aw_addr_o = aw_req_o.addr;
endmodule
