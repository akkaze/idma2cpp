# 步骤 ⑦ · idma_error_handler（错误处理，事务级）

> RTL：`idma/src/backend/idma_error_handler.sv`
> C++：`cpp_model/backend/error_handler_cpp.h`
> wrapper：`verif/wrappers/error_handler_wrap.sv`（MetaFifoDepth=4）

## RTL 功能

AXI manager 侧读写错误处理 FSM（IDLE/WAIT/WAIT_LAST_W/EMIT_EXTRA_RSP/LEG_FLUSH）：

- **IDLE 直通**：正常写响应（`w_dp` OKAY 且 last burst）同拍生成；
  写错误 / 读错误时组装错误响应（cause、err_type、burst_addr），读错误优先级最高。
- burst 地址队列（`cc_stream_fifo_optimal_wrap`，Depth=4，走 FIFO 分支）记录
  在途读/写 burst 地址，错误响应携带队头地址。
- FSM 恢复流程（等 eh → 补发响应 → flush/kill legalizer）为握手/恢复细节。

## C++ 模型（事务级）

只建模 **IDLE 直通态的组合响应功能**（**LAT = 0**，响应与 datapath 响应同拍）：

```cpp
if (w_resp == OKAY && w_valid && w_last_burst) rsp_valid = true;       // 正常
if (w_resp != OKAY && w_valid)  { BUS_WRITE 错误包 }                    // 写错误
if (r_resp != OKAY && r_valid)  { BUS_READ  错误包（覆盖） }            // 读错误最高优先级
```

- `r/w_addr_head`（地址队头）作为模型输入，**队列由调用方显式外置**（TB/顶层用
  `std::deque` 维护：consume 加载、响应握手弹出；写侧任意响应弹出，读侧仅 last 弹出）。
- FSM 恢复（WAIT/EMIT_EXTRA_RSP/LEG_FLUSH）的阻塞拍数由顶层事件拍号计入
  （错误后额外阻塞约 2 拍）；`w_last_burst=1` 的错误（WAIT_LAST_W 分支）归顶层。

## latency 推导

响应组合生成 ⇒ **LAT = 0**；恢复延迟为控制开销，不进入单笔事务延迟。

## Driver / Monitor / Scoreboard

| 角色 | 组件 | 行为 |
|---|---|---|
| Driver | 自定义循环 | 14 拍定向场景：加载地址 → 正常响应 / 写错误 / 读错误 / 双错误 + eh 恢复 |
| Monitor | 自定义循环 | 逐拍采样 6 字段响应元组 |
| Scoreboard | `Scoreboard<...>` | 输出元组整体相等 + `LAT=0`（同拍） |
| 状态外置 | `std::deque` × 2 | r/w burst 地址队列（TB 维护，喂模型队头） |

## 对拍结果

- 14 拍定向场景（含优先级覆盖、恢复编排），**PASS**。
