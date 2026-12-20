# 依赖 ③ · cc_passthrough_stream_fifo（直通 stream FIFO）

> RTL：`deps/common_cells/src/cc_passthrough_stream_fifo.sv`
> C++：[common_cells2cpp](https://github.com/akkaze/common_cells2cpp) · `cpp_model/deps/common_cells/cc_passthrough_stream_fifo_cpp.h`（submodule）
> wrapper：`verif/wrappers/cc_passthrough_stream_fifo_wrap.sv`（W=8、Depth=3、SameCycleRW=1，与 dataflow_element 内部 lane 配置一致）

## RTL 功能

不切断时序路径的 stream FIFO：读写指针带翻转位；满时若 `SameCycleRW` 且同拍
`ready_i && valid_o` 则允许同拍写读，提高缓冲利用率。iDMA 的 dataflow_element
每 lane 例化一个（Depth=3）。

## C++ 模型（事务级）

恒等映射 + **LAT = 1**；满时同拍读写（SameCycleRW）属握手细节，由外部队列承载。

## latency 推导

`out_ready` 恒 1 的稳态下占用恒为 1 ⇒ 每笔 **LAT = 1**。

## Driver / Monitor / Scoreboard

| 角色 | 组件 | 行为 |
|---|---|---|
| Driver | `StreamDriver` | valid/ready 握手推进 216 笔激励 |
| Monitor | `StreamMonitor` | `out_valid && out_ready` 拍采样 |
| Scoreboard | `Scoreboard<uint32_t>` | 输出相等 + `resp-issue==1` |

## 对拍结果

- 定向 16 笔 + 随机 200 笔，共 **216 笔**，**PASS**。
