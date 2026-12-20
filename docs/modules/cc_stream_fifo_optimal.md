# 依赖 ⑤ · cc_stream_fifo_optimal_wrap（深度选型 FIFO）

> RTL：`deps/common_cells/src/cc_stream_fifo_optimal_wrap.sv`
> C++：[common_cells2cpp](https://github.com/akkaze/common_cells2cpp) · `cc_stream_fifo_optimal_wrap_cpp.h`（submodule）
> wrapper：`cc_stream_fifo_optimal_d2_wrap.sv`（Depth=2 → spill register 分支）

## RTL 功能

按深度选最优实现：Depth==2 → `cc_spill_register_flushable`（usage 输出 'x）；
Depth>2 → `cc_stream_fifo`。iDMA 的 channel_coupler / error_handler / inst64_top 使用
（error_handler MetaFifoDepth=4 走 FIFO 分支）。

## C++ 模型（事务级）

恒等映射 + **LAT = 1**。两个分支的可见延迟一致，模型按 Depth 文档化选型。
覆盖方式：本 TB 验 Depth=2（spill 分支），FIFO 分支由 `tb_cc_stream_fifo` 与
`tb_error_handler`（Depth=4）覆盖。

## latency 推导

两个分支均为"下一拍可见" ⇒ **LAT = 1**。

## Driver / Monitor / Scoreboard

| 角色 | 组件 | 行为 |
|---|---|---|
| Driver | `StreamDriver` | valid/ready 握手推进 216 笔激励 |
| Monitor | `StreamMonitor` | `out_valid && out_ready` 拍采样 |
| Scoreboard | `Scoreboard<uint32_t>` | 输出相等 + `resp-issue==1` |

## 对拍结果

- 216 笔（定向 16 + 随机 200），**PASS**。
