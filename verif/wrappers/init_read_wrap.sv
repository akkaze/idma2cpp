// 固定 init_read 的类型与 StrbWidth，并把 16 字节 buffer 打包成两个 64-bit 端口
module init_read_wrap (
  input  logic [3:0]  r_dp_offset,
  input  logic [3:0]  r_dp_tailer,
  input  logic [3:0]  r_dp_shift,
  input  logic        r_dp_valid,
  input  logic        r_dp_ready,

  input  logic [63:0] meta_req_chan,
  input  logic        meta_valid,

  input  logic [63:0] read_rsp_data_lo,
  input  logic [63:0] read_rsp_data_hi,
  input  logic        read_rsp_valid,
  input  logic        read_rsp_req_ready,

  input  logic [15:0] buffer_in_ready,

  output logic        r_dp_ready_o,
  output logic        r_dp_valid_o,
  output logic [1:0]  r_dp_rsp_resp,
  output logic        r_dp_rsp_last,
  output logic        r_dp_rsp_first,

  output logic        read_meta_ready,
  output logic [63:0] read_req_chan,
  output logic        read_req_valid,
  output logic        read_req_rsp_ready,

  output logic [15:0] buffer_in_valid,
  output logic        buffer_in_beat,
  output logic [63:0] buffer_in_lo,
  output logic [63:0] buffer_in_hi
);

  typedef logic [7:0]  byte_t;
  typedef logic [15:0] strb_t;

  typedef struct packed {
    logic [3:0] offset;
    logic [3:0] tailer;
    logic [3:0] shift;
  } r_dp_req_t;

  typedef struct packed {
    logic [1:0] resp;
    logic       last;
    logic       first;
  } r_dp_rsp_t;

  typedef struct packed {
    logic [63:0] req_chan;
  } init_meta_t;

  typedef struct packed {
    init_meta_t init;
  } read_meta_chan_t;

  typedef struct packed {
    logic [63:0] req_chan;
    logic        req_valid;
    logic        rsp_ready;
  } read_req_t;

  typedef struct packed {
    logic [127:0] init;
  } init_rsp_chan_t;

  typedef struct packed {
    init_rsp_chan_t rsp_chan;
    logic           rsp_valid;
    logic           req_ready;
  } read_rsp_t;

  r_dp_req_t r_dp_req;
  r_dp_rsp_t r_dp_rsp;
  read_meta_chan_t read_meta_req;
  read_req_t read_req;
  read_rsp_t read_rsp;
  byte_t [15:0] buffer_in;
  strb_t buffer_in_valid_s;
  logic buffer_in_beat_s;

  assign r_dp_req.offset = r_dp_offset;
  assign r_dp_req.tailer = r_dp_tailer;
  assign r_dp_req.shift  = r_dp_shift;

  assign read_meta_req.init.req_chan = meta_req_chan;

  assign read_rsp.rsp_chan.init = {read_rsp_data_hi, read_rsp_data_lo};
  assign read_rsp.rsp_valid     = read_rsp_valid;
  assign read_rsp.req_ready     = read_rsp_req_ready;

  idma_init_read #(
    .StrbWidth        (16),
    .byte_t           (byte_t),
    .strb_t           (strb_t),
    .read_req_t       (read_req_t),
    .read_rsp_t       (read_rsp_t),
    .r_dp_req_t       (r_dp_req_t),
    .r_dp_rsp_t       (r_dp_rsp_t),
    .read_meta_chan_t (read_meta_chan_t)
  ) dut (
    .r_dp_req_i          (r_dp_req),
    .r_dp_valid_i        (r_dp_valid),
    .r_dp_ready_o        (r_dp_ready_o),
    .r_dp_rsp_o          (r_dp_rsp),
    .r_dp_valid_o        (r_dp_valid_o),
    .r_dp_ready_i        (r_dp_ready),
    .read_meta_req_i     (read_meta_req),
    .read_meta_valid_i   (meta_valid),
    .read_meta_ready_o   (read_meta_ready),
    .read_req_o          (read_req),
    .read_rsp_i          (read_rsp),
    .buffer_in_o         (buffer_in),
    .buffer_in_valid_o   (buffer_in_valid_s),
    .buffer_in_beat_o    (buffer_in_beat_s),
    .buffer_in_ready_i   (buffer_in_ready)
  );

  assign r_dp_rsp_resp  = r_dp_rsp.resp;
  assign r_dp_rsp_last  = r_dp_rsp.last;
  assign r_dp_rsp_first = r_dp_rsp.first;

  assign read_req_chan      = read_req.req_chan;
  assign read_req_valid    = read_req.req_valid;
  assign read_req_rsp_ready = read_req.rsp_ready;

  assign buffer_in_valid = buffer_in_valid_s;
  assign buffer_in_beat  = buffer_in_beat_s;

  always_comb begin
    buffer_in_lo = '0;
    buffer_in_hi = '0;
    for (int i = 0; i < 8; i++) begin
      buffer_in_lo[i*8 +: 8] = buffer_in[i];
      buffer_in_hi[i*8 +: 8] = buffer_in[i + 8];
    end
  end

endmodule
