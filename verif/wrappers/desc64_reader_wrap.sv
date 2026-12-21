// 固定 idma_desc64_reader 参数：AddrWidth=64、DataWidth=64
// 端口展平：R 通道 (data/last/valid) 进；译码出的 idma_req / next_addr / do_irq 出
// 描述符布局：beat0={flags,length}、beat1=next、beat2=src_addr、beat3(last)=dest_addr
module desc64_reader_wrap (
  input  logic        clk,
  input  logic        rst_n,

  // AXI R 通道（描述符取指数据流）
  input  logic [63:0] r_data,
  input  logic        r_last,
  input  logic        r_valid,
  input  logic        req_ready,

  // 译码输出（idma_req_t 展平）
  output logic [31:0] req_length,
  output logic [63:0] req_src_addr,
  output logic [63:0] req_dst_addr,
  output logic [7:0]  req_axi_id,
  output logic [1:0]  req_src_burst,
  output logic [3:0]  req_src_cache,
  output logic [1:0]  req_dst_burst,
  output logic [3:0]  req_dst_cache,
  output logic        req_decouple_aw,
  output logic        req_decouple_rw,
  output logic        req_reduce_len,
  output logic        req_dst_reduce_len,
  output logic        req_valid,
  output logic [63:0] next_addr,
  output logic        next_valid,
  output logic        do_irq,
  output logic        do_irq_valid,
  output logic        inflight
);
  typedef logic [63:0] addr_t;
  typedef logic [7:0] axi_id_t;

  typedef struct packed {
    logic [1:0] burst;
    logic [3:0] cache;
    logic       lock;
    logic [2:0] prot;
    logic [3:0] qos;
    logic [3:0] region;
  } idma_axi_opt_t;

  typedef struct packed {
    logic       decouple_aw;
    logic       decouple_rw;
    logic [2:0] src_max_llen;
    logic [2:0] dst_max_llen;
    logic       src_reduce_len;
    logic       dst_reduce_len;
  } backend_opt_t;

  typedef struct packed {
    axi_id_t       axi_id;
    idma_axi_opt_t src;
    idma_axi_opt_t dst;
    backend_opt_t  beo;
  } idma_options_t;

  typedef struct packed {
    logic [31:0] length;
    addr_t       src_addr;
    addr_t       dst_addr;
    addr_t       aux_addr_r;
    addr_t       aux_addr_w;
    idma_options_t opt;
  } idma_req_t;

  typedef struct packed {
    logic [63:0] data;
    logic        last;
  } axi_r_chan_t;

  typedef struct packed {
    logic [31:0] flags;
    logic [31:0] length;
    addr_t       next;
    addr_t       src_addr;
    addr_t       dest_addr;
  } descriptor_t;

  idma_req_t   req;
  logic        req_vld, req_rdy, next_vld, irq_vld, irq;
  addr_t       nxt_addr;

  idma_desc64_reader #(
    .AddrWidth   (64),
    .DataWidth   (64),
    .idma_req_t  (idma_req_t),
    .descriptor_t(descriptor_t),
    .axi_r_chan_t(axi_r_chan_t),
    .addr_t      (addr_t)
  ) dut (
    .clk_i                  (clk),
    .rst_ni                 (rst_n),
    .r_chan_i               (axi_r_chan_t'{data: r_data, last: r_last}),
    .r_chan_valid_i         (r_valid),
    .r_chan_ready_o         ( ),
    .idma_req_o             (req),
    .idma_req_valid_o       (req_vld),
    .idma_req_ready_i       (req_rdy),
    .next_descriptor_addr_o (nxt_addr),
    .next_descriptor_addr_valid_o (next_vld),
    .do_irq_o               (irq),
    .do_irq_valid_o         (irq_vld),
    .idma_req_inflight_o    (inflight)
  );

  assign req_rdy = req_ready;

  assign req_length       = req.length;
  assign req_src_addr     = req.src_addr;
  assign req_dst_addr     = req.dst_addr;
  assign req_axi_id       = req.opt.axi_id;
  assign req_src_burst    = req.opt.src.burst;
  assign req_src_cache    = req.opt.src.cache;
  assign req_dst_burst    = req.opt.dst.burst;
  assign req_dst_cache    = req.opt.dst.cache;
  assign req_decouple_aw  = req.opt.beo.decouple_aw;
  assign req_decouple_rw  = req.opt.beo.decouple_rw;
  assign req_reduce_len   = req.opt.beo.src_reduce_len;
  assign req_dst_reduce_len = req.opt.beo.dst_reduce_len;
  assign req_valid        = req_vld;
  assign next_addr        = nxt_addr;
  assign next_valid       = next_vld;
  assign do_irq           = irq;
  assign do_irq_valid     = irq_vld;
endmodule
