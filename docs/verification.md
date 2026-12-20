# 对拍结果汇总

所有已改造模块的 Driver / Monitor / Scoreboard 对拍均通过。
判定条件统一为：**功能输出元组相等**，且
`resp_cycle - issue_cycle - stall == compute()` 返回值。

## 总览

| 步骤 | 模块 | latency 规则 | 激励规模 | 结果 |
|---|---|---|---|---|
| ① | `idma_legalizer_pow2_splitter` | 纯组合，0 | 12 定向 + 200 随机 = 212 笔 | PASS |
| ② | `idma_transfer_id_gen` | 寄存器输出，1 | 250 拍 / 125 笔事件 | PASS |
| ③ | `idma_legalizer_page_splitter` | 纯组合，0 | 12 定向 + 200 随机 = 212 笔 | PASS |
| ④ | `idma_init_read` | 纯组合，0 | 12 定向 + 300 随机 = 312 笔 | PASS |
| ⑤ | `idma_init_write` | 纯组合，0 | 12 定向 + 300 随机 = 312 笔 | PASS |
| 依赖① | `cc_fifo` | 恒等，1 | 稳态流水 300 笔 + 复位态 | PASS |
| 依赖② | `cc_stream_fifo` | 恒等，1 | 16 定向 + 200 随机 = 216 笔 | PASS |
| 依赖③ | `cc_passthrough_stream_fifo` | 恒等，1 | 16 定向 + 200 随机 = 216 笔 | PASS |
| 依赖④ | `cc_spill_register_flushable` | 恒等，1 | 16 定向 + 200 随机 = 216 笔 | PASS |
| 依赖④' | `cc_spill_register` | 恒等，1 | 16 定向 + 200 随机 = 216 笔 | PASS |
| 依赖⑤ | `cc_stream_fifo_optimal_wrap`（Depth=2） | 恒等，1 | 16 定向 + 200 随机 = 216 笔 | PASS |
| 依赖⑥ | `cc_fall_through_register` | 恒等，0 | 16 定向 + 200 随机 = 216 笔 | PASS |
| ⑥ | `idma_dataflow_element` | 恒等缓冲，1 | 300 笔 + 收尾拍 | PASS |
| ⑦ | `idma_error_handler` | 组合响应，0 | 14 拍定向场景 | PASS |
| ⑧ | `idma_nd_midend`（ND→1D） | 流式发射，逐笔=idx | 5 场景 = 18 burst + 1 错误响应 | PASS |
| ⑨ | `desc64_reader`（描述符译码） | 组合于末 beat，0 | 5 描述符 × 4 beat | PASS |

```text
100% tests passed, 0 tests failed out of 16
```

## 模块输出

```text
[legalizer_pow2_splitter] PASS: 212 笔输出全部一致（功能 + latency）
[transfer_id_gen] PASS: 125 笔输出全部一致（功能 + latency）
[legalizer_page_splitter] PASS: 212 笔输出全部一致（功能 + latency）
[init_read] PASS: 312 笔输出全部一致（功能 + latency）
[init_write] PASS: 312 笔输出全部一致（功能 + latency）
[cc_fifo] PASS: 300 笔输出全部一致（功能 + latency）
[cc_stream_fifo] PASS: 216 笔输出全部一致（功能 + latency）
[cc_passthrough_stream_fifo] PASS: 216 笔输出全部一致（功能 + latency）
[cc_spill_register_flushable] PASS: 216 笔输出全部一致（功能 + latency）
[cc_spill_register] PASS: 216 笔输出全部一致（功能 + latency）
[cc_stream_fifo_optimal_d2] PASS: 216 笔输出全部一致（功能 + latency）
[cc_fall_through_register] PASS: 216 笔输出全部一致（功能 + latency）
[dataflow_element] PASS: 300 笔输出全部一致（功能 + latency）
[error_handler] PASS: 14 笔输出全部一致（功能 + latency）
[nd_midend] PASS: 18 burst + 1 错误响应全部一致（功能 + 逐笔延迟）
[desc64_reader] PASS: 5 描述符译码全部一致（功能 + latency）
```

## 覆盖点

### idma_legalizer_pow2_splitter

- 对齐/非对齐地址。
- `length_larger=0/1`。
- `length=0`、长度小于字内剩余、长度大于字内剩余。
- burst 与 subword 两类最大 2 的幂。
- 200 笔随机 `addr/length/length_larger`。

### idma_transfer_id_gen

- 复位值 `next=2`、`completed=1`。
- 连续 `issue` 触发 `next` 回绕。
- 连续 `retire` 触发 `completed` 回绕。
- `issue` 与 `retire` 同拍。
- 200 拍随机脉冲。

### idma_legalizer_page_splitter

- 非 burst / burst 两种模式。
- `reduce_len=0/1`，`max_llen` 取 0、3、7。
- 页宽截到 4 KiB 上限。
- 地址跨越页边界（如 31/32、63）。
- 200 笔随机 `addr/not_bursting/reduce_len/max_llen`。

### idma_init_read

- 对齐/非对齐 `offset`、`tailer`，以及不同 `shift`。
- 全 ready、部分 lane ready、全不 ready 的 buffer 组合。
- `r_dp_valid/r_dp_ready/read_rsp_valid` 的握手组合。
- 128-bit 读数据逐 byte 直通。
- 300 笔随机激励。

### idma_init_write

- 全 lane / 部分 lane 的 buffer valid 与 mask 匹配。
- buffer 缺少 mask 所需 lane 时不发起写。
- `dp_poison=1` 时 term/strb 清零。
- `write_rsp_req_ready=0` 时保持 `write_req_valid` 但不弹出 buffer。
- 128-bit term 逐 byte 按 mask 复制。
- 300 笔随机激励。

### common_cells 存储家族（cc_fifo / cc_stream_fifo / cc_passthrough / spill ×2 / optimal / fall_through）

- 事务级契约：恒等映射 + 常数延迟（stream 类 1，fall-through 0）。
- 稳态无反压流水（out_ready 恒 1）：占用恒为 1，逐笔 resp-issue==LAT。
- cc_fifo 额外检查复位态（empty/full）与稳态占用；队列占用/反压/clr/flush
  属握手细节，显式外置给顶层事件仿真器。

### idma_dataflow_element

- 4 lane 全 valid / 全 ready 稳态流水，逐 word resp-issue==1。
- 逐 byte 恒等映射（lane 0..3 打包成 32-bit word）。

### idma_error_handler

- 正常写响应（last burst + super_last 0/1）。
- 写错误（BUS_WRITE，burst_addr 取写地址队头）。
- 读错误（BUS_READ，last 弹出条件）。
- 同时读写错误：读错误优先级覆盖。
- eh 恢复编排（错误后一拍 CONTINUE，恢复期 datapath 静默）。
- 地址队列显式外置（std::deque），队头作为模型输入。

## 复现

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

单独查看某个模块：

```bash
./build/tb_legalizer_pow2_splitter
./build/tb_transfer_id_gen
./build/tb_legalizer_page_splitter
./build/tb_init_read
./build/tb_init_write
./build/tb_cc_fifo
./build/tb_cc_stream_fifo
./build/tb_cc_passthrough_stream_fifo
./build/tb_cc_spill_register_flushable
./build/tb_cc_spill_register
./build/tb_cc_stream_fifo_optimal
./build/tb_cc_fall_through_register
./build/tb_dataflow_element
./build/tb_error_handler
```

## 说明

iDMA 共有 48 个 RTL 源文件。当前完成了 5 个无外部依赖的叶子模块、
iDMA 实际例化的 common_cells 存储家族 7 模块（模型仓
[common_cells2cpp](https://github.com/akkaze/common_cells2cpp)），
以及依赖它们的 `dataflow_element` 与 `error_handler`；
其余模块会按 [改造路线](index.md) 继续推进，未完成的模块不会出现在本页的
PASS 列表中。

事务级建模约定：存储/控制类模块的 C++ 模型为恒等/组合函数 + 常数延迟注解，
握手、排队、反压细节不做逐拍状态机，由顶层事件仿真器持有队列状态并递推等待拍号。
