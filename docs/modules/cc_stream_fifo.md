# 依赖 ② · cc_stream_fifo（标准 stream FIFO）

> RTL：`deps/common_cells/src/cc_stream_fifo.sv`
> C++：[common_cells2cpp](https://github.com/akkaze/common_cells2cpp) · `cpp_model/deps/common_cells/cc_stream_fifo_cpp.h`（submodule）
> wrapper：`verif/wrappers/cc_stream_fifo_wrap.sv`（W=16、Depth=4）

## RTL 功能

标准 stream FIFO：内部 `cc_fifo`（FallThrough=0），`push = valid_i & ~full`、
`pop = ready_i & ~empty`，输出 `ready_o = ~full`、`valid_o = ~empty`，附带
`usage_o`。iDMA 的 error_handler 地址队列（MetaFifoDepth=4）与 inst64_top 均使用。

## C++ 模型（事务级）

恒等映射 + **LAT = 1**（与 cc_fifo 相同契约）；Depth 只影响可容纳的排队量，
排队/反压行为由调用方的外部队列承载。

## latency 推导

`out_ready` 恒 1 的稳态下占用恒为 1：每笔数据在 push 握手后下一拍出现并被读走
⇒ **LAT = 1**。

## Driver / Monitor / Scoreboard

| 角色 | 组件 | 行为 |
|---|---|---|
| Driver | `StreamDriver` | valid/ready 握手推进 216 笔激励 |
| Monitor | `StreamMonitor` | `out_valid && out_ready` 拍采样 |
| Scoreboard | `Scoreboard<uint32_t>` | 输出相等 + `resp-issue==1` |

## 对拍结果

- 定向 16 笔 + 随机 200 笔，共 **216 笔**，**PASS**。
