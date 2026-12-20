// 把参数化类型 addr_t/page_len_t/page_addr_t 固定为 32-bit
module legalizer_page_splitter_wrap (
  input  logic [31:0] addr,
  input  logic        not_bursting,
  input  logic        reduce_len,
  input  logic [2:0]  max_llen,
  output logic [31:0] num_bytes_to_pb
);
  idma_legalizer_page_splitter #(
    .BurstLen     (8),
    .OffsetWidth  (2),
    .PageAddrWidth(5),
    .addr_t       (logic [31:0]),
    .page_len_t   (logic [31:0]),
    .page_addr_t  (logic [31:0])
  ) dut (
    .addr_i           (addr),
    .not_bursting_i   (not_bursting),
    .reduce_len_i     (reduce_len),
    .max_llen_i       (max_llen),
    .num_bytes_to_pb_o(num_bytes_to_pb)
  );
endmodule
