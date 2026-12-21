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
| 依赖② | `cc_stream_fifo` | 恒等，1 | 216 稳态 + 64 反压 | PASS |
| 依赖③ | `cc_passthrough_stream_fifo` | 恒等，1 | 16 定向 + 200 随机 = 216 笔 | PASS |
| 依赖④ | `cc_spill_register_flushable` | 恒等，1 | 16 定向 + 200 随机 = 216 笔 | PASS |
| 依赖④' | `cc_spill_register` | 恒等，1 | 16 定向 + 200 随机 = 216 笔 | PASS |
| 依赖⑤ | `cc_stream_fifo_optimal_wrap`（Depth=2） | 恒等，1 | 16 定向 + 200 随机 = 216 笔 | PASS |
| 依赖⑥ | `cc_fall_through_register` | 恒等，0 | 16 定向 + 200 随机 = 216 笔 | PASS |
| ⑥ | `idma_dataflow_element` | 恒等缓冲，1 | 300 笔 + 收尾拍 | PASS |
| ⑦ | `idma_error_handler` | 组合响应，0 | 14 拍定向场景 | PASS |
| ⑧ | `idma_nd_midend`（ND→1D） | 流式发射，逐笔=idx | 5 场景 = 18 burst + 1 错误响应 | PASS |
| ⑨ | `desc64_reader`（描述符译码） | 组合于末 beat，0 | 5 描述符 × 4 beat | PASS |
| ⑩ | `idma_channel_coupler` | FIFO + fall-through，1 | 100 笔 | PASS |
| ⑪ | `idma_otf_transpose` | 流式，逐 beat | 20 笔 | PASS |
| ⑫ | `idma_otf_compute` | 转置 `NE+1` / MX `1` | 8 笔 | PASS |
| ⑬ | `idma_rt_midend` | 组合，0 | 12 笔 | PASS |
| ⑭ | `idma_inst64_events` | 组合，0 | 333 笔 | PASS |
| ⑮ | `backend_axi` | 无常数 latency | 6 场景 | PASS |
| ⑯ | `inst64_top` E2E | 事件模型 `done_cycle` | 11 场景 + 队列自检 | PASS |

```text
100% tests passed, 0 tests failed out of 24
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
[cc_stream_fifo_bp] PASS: sent=64 recv=64
[cc_passthrough_stream_fifo] PASS: 216 笔输出全部一致（功能 + latency）
[cc_spill_register_flushable] PASS: 216 笔输出全部一致（功能 + latency）
[cc_spill_register] PASS: 216 笔输出全部一致（功能 + latency）
[cc_stream_fifo_optimal_d2] PASS: 216 笔输出全部一致（功能 + latency）
[cc_fall_through_register] PASS: 216 笔输出全部一致（功能 + latency）
[dataflow_element] PASS: 300 笔输出全部一致（功能 + latency）
[error_handler] PASS: 14 笔输出全部一致（功能 + latency）
[nd_midend] PASS: 18 burst + 1 错误响应全部一致（功能 + 逐笔延迟）
[desc64_reader] PASS: 5 描述符译码全部一致（功能 + latency）
[channel_coupler_aw] PASS: 100 笔输出全部一致（功能 + latency）
[otf_transpose] PASS: 20 笔输出全部一致（功能 + latency）
[otf_compute_tp] PASS: 8 笔输出全部一致（功能 + latency）
[rt_midend_nd] PASS: 12 笔输出全部一致（功能 + latency）
[inst64_events] PASS: 333 笔输出全部一致（功能 + latency）
[backend_axi_copy] PASS: 6/6 用例全部一致（功能 + 计数 + 守卫）
[E2E] PASS: inst64 -> nd -> backend -> AXI 全部用例通过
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
- `cc_stream_fifo` 额外提供 `step(in_valid, din, out_ready)` 队列模型（Depth=4）：
  - 内部持有 `std::deque`，模拟 `push/pop`、`usage/full/empty`；
  - 逐拍比较 `out_valid/out_data/in_ready/usage_o`，覆盖空队列、满队列、
    同拍 push/pop 和 `out_ready` 反压；
  - `compute()` 仍保留为“out_ready 恒 1”的稳态快路径，原 `StreamEnv` 无需修改；
  - 新增 `cc_stream_fifo_bp` 用例：随机 `in_valid/out_ready`，64 笔全部收发一致。
- `cc_fifo` 额外检查复位态（empty/full）与稳态占用；其余队列占用/反压/clr/flush
  仍显式外置给顶层事件仿真器。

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

### idma_channel_coupler

- AW 入队、FIFO 释放、fall-through valid 路径。
- FIFO 满/空、`aw_ready` 反压与复位。
- 100 笔定向 + 随机。

### idma_otf_transpose / idma_otf_compute

- 2×2、4×4、8×8 等 transpose 尺寸与 lane 宽度。
- data/strb 同步转置，`NE` 拍流式输出。
- MX quant/dequant 与 passthrough 分支。
- 分别 20 笔、8 笔。

### idma_rt_midend

- 12 笔 ND 请求的 RT 选择。
- 覆盖 choice FIFO 与 ND 请求原样输出。
- 纯组合，`LAT=0`。

### idma_inst64_events

- AXI AW/AR/R/W/B 的 valid/ready/done/stall 事件。
- `num_bytes_written` 按 W 通道 `strb` popcount。
- OBI 读写事件与 `dma_busy`。
- 16 种 strb 全取值 + 300 笔随机，共 333 笔。

### backend_axi

- 对齐/非对齐 src、dst，以及跨页传输。
- 1–2 笔 AR/AW burst，读写字节计数。
- 目标守卫区、源区只读、transfer id。
- 无常数 latency，按实际 AXI 事务完成拍判定。

### 端到端：inst64_top（Xdma → ND → backend → AXI）

- DUT 为 `idma_inst64_top`，固定 AXI-only、单通道、32-bit AXI、`NumAxInFlight=2`。
- TB 驱动 `DMSRC/DMDST/DMSTR/DMREP/DMCPY/DMSTATI`，AXI 从端维护多笔
  outstanding 读写队列，并周期性拉低 ready 制造反压。
- 覆盖 1D 64B/256B、2D 4×8B（触发 `nd_midend` 分解）、2D + AXI 反压、
  4 笔连续 DMCPY（触发 frontend request FIFO 入队/反压）。
- 新增 1-beat ND 单笔用例：`b_done=11`，模型一致。
- 新增 ND 列表用例：连续 1/2/3 笔 2D 传输，`b_done` 分别为
  `16 / 25 / 31`，带反压的 3 笔短 burst 列表为 `46`，模型逐项一致。
- 模型对 1-beat ND burst 增加短 burst 边界拍：首笔 `+1`，
  列表中后续短 burst 再 `+1`（共 `+2`）。
- 检查目标数据、源区只读、守卫区、transfer id；同时比较 AXI 最后 B 响应拍
  与顶层事件模型的 `done_cycle`。
- 顶层事件模型 `inst64_top_event_cpp` 持有 frontend request FIFO 与
  `nd_midend` 输出的 burst FIFO 占用，直接实例化 `cc_stream_fifo_cpp` 并复用其
  `push/pop/usage/full` 状态；按“非 stall 拍推进一个 work_unit”递推；
  E2E TB 逐用例比较模型 `done_cycle` 与 AXI 最后 B 响应拍，当前 1D/2D/反压/
  4 笔 FIFO 用例全部一致。
- 队列占用实测：2D 用例 `burst_fifo` 占满 `4/4`，4 笔连续 1D 用例占用 `3/4`；
  `req_fifo` 因 ND 及时展开，稳态最大占用为 `1/3`。

#### 顶层事件模型校准常量

当前校准配置：32-bit AXI、单通道、`NumAxInFlight=2`、`DMAReqFifoDepth=3`。

| 常量 | 值 | 含义 |
|---|---|---|
| `startup_cycles` | `4` | 前端/ND/backend 固定填充拍数；第一笔 beat 之前的工作单元 |
| `arrival_interval` | `4` / `6` | 4 笔连续 DMCPY 的间隔为 4；ND 列表每笔多 DMSTR/DMREP，间隔为 6 |
| `stall_period` / `stall_high` | `9` / `3` | 每 9 拍中第 6–8 拍拉低 AXI ready，即反压占 3/9 |
| `req_fifo_depth` | `3` | frontend request FIFO 深度，模型记录其占用与满时入队阻塞 |
| `burst_fifo_depth` | `4` | `nd_midend` 分解后的 1D burst 队列深度，模型记录 burst 占用与展开阻塞 |
| `first_arrival` | 1D=`0`，2D=`2`，ND 列表=`4` | 1D 的 DMSRC/DMDST 在计时前完成；2D 的 DMSTR/DMREP 占 2 拍；ND 列表首笔 DMCPY 前还有 DMSRC/DMDST |
| `short_burst_overhead` | 首笔短 burst=`1`，列表中后续=`2` | 1-beat ND burst 的额外边界拍 |

递推关系：

- `work_units = startup_cycles + Σ beats + short_burst_overhead`，
  其中 `beats = ceil(len_bytes / 4) × reps`。
- 每个非 stall 拍推进一个 `work_unit`；stall 拍不推进。
- `done_cycle = 最后一笔 beat 完成的下一拍`，对应 AXI 最后 B 响应拍。
- 实测 TB 的 `cycles` 还包含 `DMSTATI` 轮询，通常比 `b_done` 多 4 拍；对拍使用 `b_done`。
- 模型自检会把 `req_fifo_depth` / `burst_fifo_depth` 压到 1，确认两级 FIFO 的
  `full_cycles > 0`，避免队列状态只是摆设。

> 修改 AXI 位宽、`NumAxInFlight`、FIFO 深度或 stall 模式后，需要重新校准
> `startup_cycles`、`arrival_interval` 和 `stall_period/stall_high`。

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
./build/tb_nd_midend
./build/tb_desc64_reader
./build/tb_inst64_events
./build/tb_channel_coupler
./build/tb_otf_transpose
./build/tb_otf_compute
./build/tb_rt_midend
./build/tb_backend_axi
./build/tb_e2e_inst64
```

## 说明

iDMA 共有 48 个 RTL 源文件。当前完成了 14 个 iDMA 模块、1 个 `inst64_top`
端到端事件模型，以及 iDMA 实际例化的 common_cells 存储家族 7 模块（模型仓
[common_cells2cpp](https://github.com/akkaze/common_cells2cpp)）；
其余模块会按 [改造路线](index.md) 继续推进，未完成的模块不会出现在本页的
PASS 列表中。

事务级建模约定：除 `cc_stream_fifo` 外，存储/控制类模块的 C++ 模型为恒等/组合
函数 + 常数延迟注解；`cc_stream_fifo` 额外提供带队列状态的 `step()`。
`inst64_top_event_cpp` 复用该队列模型，持有 request/burst FIFO，并与 E2E TB
逐用例比较 `done_cycle`。
