# idma2cpp

将 [pulp-platform/iDMA](https://github.com/pulp-platform/iDMA) 的 RTL 按
[rtl2cpp](https://github.com/akkaze/rtl2cpp) 方法改写为纯 C++ latency 模型。

- `idma/`：上游 iDMA，作为 git submodule，保持黄金 RTL 不改动。
- `cpp_model/`：纯 C++ 模型，按 `idma/src` 的 `common/backend/midend/frontend` 分层；
  `int compute(...)` 返回 latency，功能输出走引用。
- `tb/`：Verilator 对拍，统一 Driver / Monitor / Scoreboard。
- `verif/common/`：模板化验证组件。
- `verif/wrappers/`：把 iDMA 的参数化端口展平给 Verilator。
- `docs/`：mkdocs 站点，记录每个模块的改造与对拍结果。

## 当前进度

| 模块 | 类型 | latency | 状态 |
|---|---|---|---|
| `idma_legalizer_pow2_splitter` | 纯组合 | 0 | PASS |
| `idma_legalizer_page_splitter` | 纯组合 | 0 | PASS |
| `idma_transfer_id_gen` | 计数器 | 1 | PASS |
| `idma_init_read` / `idma_init_write` | 纯组合 | 0 | PASS |
| `idma_dataflow_element` | 4-lane 缓冲 | 1 | PASS |
| `idma_error_handler` | 错误响应 | 0 | PASS |
| `idma_nd_midend` | ND→1D 分解 | 逐笔=idx | PASS |
| `idma_rt_midend` | RT 选择 | 0 | PASS |
| `desc64_reader` | 描述符译码 | 0 | PASS |
| `idma_inst64_events` | 事件计数 | 0 | PASS |
| `idma_channel_coupler` | AW 通道耦合 | 1 | PASS |
| `idma_otf_transpose` | 转置 | 逐 beat | PASS |
| `idma_otf_compute` | 转置 / MX | NE+1 / 1 | PASS |
| `backend_axi` | AXI 读写后端 | 无常数 latency | PASS |
| `inst64_top` E2E | 前端→ND→backend→AXI | 事件模型 `done_cycle` | PASS |
| common_cells 存储家族 | FIFO / spill / optimal / fall-through | 0 或 1 | PASS |

当前 `ctest` 为 **24 项**：23 个功能 TB + 1 个 `idma_rtl_rw_axi` lint。
其中 `cc_stream_fifo` 同时提供稳态 `compute()` 和带队列状态的 `step()`；
`inst64_top` E2E 覆盖 1D、2D、ND 列表、FIFO 反压与 1-beat 短 burst。

iDMA 共 48 个 RTL 源文件，按“叶子优先、从内往外”继续推进；完整路线见
[docs/index.md](docs/index.md)。

## 构建与对拍

```bash
git clone --recursive https://github.com/akkaze/idma2cpp.git
cd idma2cpp
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

文档：

```bash
pip install mkdocs mkdocs-material mkdocs-d2-plugin
export PATH=$HOME/go/bin:$PATH
mkdocs serve
```

## 约定

- RTL 与 C++ 模型一一对应，文件名小写蛇形。
- `compute()` 是 `const` 纯函数；时序状态显式外置。
- 固定延迟用 `static constexpr int LAT`；数据相关延迟由返回值给出。
- 每个模块的 TB 必须走 Driver → Monitor → Scoreboard，判定
  `resp_cycle - issue_cycle - stall == compute()`。
- 顶层对拍同时严格比较功能与端到端 `done_cycle`。

## License

本仓库的 C++ 模型、TB 与文档使用 MIT License；`idma/` 子模块沿用上游
Solderpad Hardware License v0.51。
