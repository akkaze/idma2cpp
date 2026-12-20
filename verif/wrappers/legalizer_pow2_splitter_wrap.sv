// 把参数化类型 addr_t/len_t 固定为 32-bit，便于 Verilator 展平端口
module legalizer_pow2_splitter_wrap (
  input  logic [31:0] addr,
  input  logic [31:0] length,
  input  logic        length_larger,
  output logic [31:0] bytes_to_transfer
);
  idma_legalizer_pow2_splitter #(
    .OffsetWidth   (2),
    .PageAddrWidth (3),
    .addr_t        (logic [31:0]),
    .len_t         (logic [31:0])
  ) dut (
    .addr_i              (addr),
    .length_i            (length),
    .length_larger_i     (length_larger),
    .bytes_to_transfer_o (bytes_to_transfer)
  );
endmodule
