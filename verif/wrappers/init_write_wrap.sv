// 固定 init_write 的类型与 StrbWidth，并把 16 字节 buffer / 128-bit term 拆成 64-bit 端口
module init_write_wrap (
  input  logic [3:0]  w_dp_offset,
  input  logic [3:0]  w_dp_tailer,
  input  logic        w_dp_valid,
  input  logic        w_dp_ready,
  input  logic        dp_poison,

  input  logic [7:0]  meta_cfg,
  input  logic [3:0]  meta_id,
  input  logic [63:0] meta_term_lo,
  input  logic [63:0] meta_term_hi,
  input  logic [15:0] meta_strb,
  input  logic        meta_valid,

  input  logic        write_rsp_req_ready,
  input  logic        write_rsp_rsp_valid,

  input  logic [63:0] buffer_out_lo,
  input  logic [63:0] buffer_out_hi,
  input  logic [15:0] buffer_out_valid,

  output logic        w_dp_ready_o,
  output logic        w_dp_valid_o,
  output logic [9:0]  w_dp_rsp_o,

  output logic        write_meta_ready,
  output logic        write_req_valid,
  output logic [7:0]  write_req_cfg,
  output logic [3:0]  write_req_id,
  output logic [63:0] write_req_term_lo,
  output logic [63:0] write_req_term_hi,
  output logic [15:0] write_req_strb,
  output logic        write_req_rsp_ready,

  output logic        w_chan_valid,
  output logic        w_chan_ready,
  output logic        w_chan_first,

  output logic [15:0] buffer_out_ready,
  output logic [15:0] buffer_out_offer,
  output logic [15:0] buffer_out_consumed
);

  typedef logic [7:0]   byte_t;
  typedef logic [15:0]  strb_t;
  typedef logic [127:0] data_t;

  typedef struct packed {
    logic [7:0]   cfg;
    logic [3:0]   id;
    logic [127:0] term;
    logic [15:0]  strb;
  } write_chan_t;

  typedef struct packed {
    write_chan_t req_chan;
  } write_meta_init_t;

  typedef struct packed {
    write_meta_init_t init;
  } write_meta_channel_t;

  typedef struct packed {
    write_chan_t req_chan;
    logic        req_valid;
    logic        rsp_ready;
  } write_req_t;

  typedef struct packed {
    logic req_ready;
    logic rsp_valid;
  } write_rsp_t;

  typedef struct packed {
    logic [3:0] offset;
    logic [3:0] tailer;
  } w_dp_req_t;

  typedef struct packed {
    logic [1:0] resp;
    logic [7:0] user;
  } w_dp_rsp_t;

  w_dp_req_t w_dp_req;
  w_dp_rsp_t w_dp_rsp;
  write_meta_channel_t write_meta_req;
  write_req_t write_req;
  write_rsp_t write_rsp;
  byte_t [15:0] buffer_out;

  assign w_dp_req.offset = w_dp_offset;
  assign w_dp_req.tailer = w_dp_tailer;

  assign write_meta_req.init.req_chan.cfg  = meta_cfg;
  assign write_meta_req.init.req_chan.id   = meta_id;
  assign write_meta_req.init.req_chan.term = {meta_term_hi, meta_term_lo};
  assign write_meta_req.init.req_chan.strb = meta_strb;

  assign write_rsp.req_ready = write_rsp_req_ready;
  assign write_rsp.rsp_valid = write_rsp_rsp_valid;

  always_comb begin
    for (int i = 0; i < 8; i++) begin
      buffer_out[i]     = buffer_out_lo[i*8 +: 8];
      buffer_out[i + 8] = buffer_out_hi[i*8 +: 8];
    end
  end

  idma_init_write #(
    .StrbWidth              (16),
    .MaskInvalidData        (1'b1),
    .byte_t                 (byte_t),
    .data_t                 (data_t),
    .strb_t                 (strb_t),
    .write_req_t            (write_req_t),
    .write_rsp_t            (write_rsp_t),
    .w_dp_req_t             (w_dp_req_t),
    .w_dp_rsp_t             (w_dp_rsp_t),
    .write_meta_channel_t   (write_meta_channel_t)
  ) dut (
    .w_dp_req_i           (w_dp_req),
    .w_dp_valid_i         (w_dp_valid),
    .w_dp_ready_o         (w_dp_ready_o),
    .dp_poison_i          (dp_poison),
    .w_dp_rsp_o           (w_dp_rsp),
    .w_dp_valid_o         (w_dp_valid_o),
    .w_dp_ready_i         (w_dp_ready),
    .write_meta_req_i     (write_meta_req),
    .write_meta_valid_i   (meta_valid),
    .write_meta_ready_o   (write_meta_ready),
    .write_req_o          (write_req),
    .write_rsp_i          (write_rsp),
    .w_chan_valid_o       (w_chan_valid),
    .w_chan_ready_o       (w_chan_ready),
    .w_chan_first_o       (w_chan_first),
    .buffer_out_i         (buffer_out),
    .buffer_out_valid_i   (buffer_out_valid),
    .buffer_out_ready_o   (buffer_out_ready),
    .buffer_out_offer_o   (buffer_out_offer),
    .buffer_out_consumed_o(buffer_out_consumed)
  );

  assign w_dp_rsp_o = {w_dp_rsp.resp, w_dp_rsp.user};

  assign write_req_valid     = write_req.req_valid;
  assign write_req_cfg       = write_req.req_chan.cfg;
  assign write_req_id        = write_req.req_chan.id;
  assign write_req_term_lo   = write_req.req_chan.term[63:0];
  assign write_req_term_hi   = write_req.req_chan.term[127:64];
  assign write_req_strb      = write_req.req_chan.strb;
  assign write_req_rsp_ready = write_req.rsp_ready;

endmodule
