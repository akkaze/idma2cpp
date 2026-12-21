# idma2cpp · iDMA RTL → 纯 C++ 模型

把 [pulp-platform/iDMA](https://github.com/pulp-platform/iDMA) 按
[rtl2cpp](https://github.com/akkaze/rtl2cpp) 的方法改写为**纯 C++ latency 模型**：
每个模块一个 `compute()`，每个模块一套 Driver / Monitor / Scoreboard 对拍。

iDMA 以 git submodule 的形式放在 `idma/`，**黄金 RTL 不改动**；
本仓库只新增 C++ 模型、Verilator wrapper、对拍和文档。

## 当前进度

已固定上游 `iDMA v0.7.4`（`a6b1d66`）与 `common_cells v2.0.0-beta.3`（`63b7c50`）。
iDMA 共有 48 个 RTL 源文件，按"叶子优先、从内往外"推进；当前完成 14 个 iDMA
模块、1 个 `inst64_top` 端到端事件模型，以及 common_cells 存储家族 7 模块
[common_cells2cpp](https://github.com/akkaze/common_cells2cpp)（以 submodule 引入）。
`ctest` 共 **24 项**：23 个功能 TB + 1 个 `idma_rtl_rw_axi` lint。

| 模块 | 类型 | latency | 状态 |
|---|---|---|---|
| `idma_legalizer_pow2_splitter` | 纯组合 | 0 | PASS |
| `idma_transfer_id_gen` | 计数器 | 1 | PASS |
| `idma_legalizer_page_splitter` | 纯组合 | 0 | PASS |
| `idma_init_read` | 纯组合 | 0 | PASS |
| `idma_init_write` | 纯组合 | 0 | PASS |
| `idma_dataflow_element` | 4-lane 缓冲 | 1 | PASS |
| `idma_error_handler` | 错误响应（事务级） | 0 | PASS |
| `idma_nd_midend` | ND→1D 分解（流式） | 逐笔=idx | PASS |
| `idma_rt_midend` | RT 选择 | 0 | PASS |
| `desc64_reader` | 描述符→1D 请求 | 0 | PASS |
| `idma_inst64_events` | AXI/OBI 事件计数 | 0 | PASS |
| `idma_channel_coupler` | AW 通道耦合 | 1 | PASS |
| `idma_otf_transpose` | on-the-fly 转置 | 逐 beat | PASS |
| `idma_otf_compute` | 转置 / MX | NE+1 / 1 | PASS |
| `backend_axi` | AXI 读写后端 | 无常数 latency | PASS |
| `cc_fifo` / `cc_stream_fifo` / `cc_passthrough` | 依赖存储 | 1 | PASS |
| `cc_spill_register(_flushable)` / `cc_stream_fifo_optimal` | 依赖寄存 | 1 | PASS |
| `cc_fall_through_register` | 依赖直通 | 0 | PASS |
| `inst64_top` E2E | Xdma → ND → backend → AXI | 事件模型 `done_cycle` | PASS |

## 事务级建模约定

存储/控制类模块的 C++ 模型 = **恒等/组合函数 + 常数延迟注解**：
握手、排队、反压等时序细节不做逐拍状态机，由顶层事件仿真器持有队列状态
并递推等待拍号。模型只承诺"结果正确 + 延迟正确"。

例外是 `cc_stream_fifo`：它额外提供带 `push/pop/usage/full` 的 `step()` 队列模型，
用于覆盖满队列、同拍读写和 `out_ready` 反压；`compute()` 仍保留为稳态快路径。
`inst64_top_event_cpp` 直接复用该队列模型，持有 request FIFO 与 ND burst FIFO，
并与 E2E TB 的 AXI 最后 B 响应拍逐用例对拍。

## iDMA 架构与改造边界

```d2
direction: down
**.style.font-size: 26
(** -> **)[*].style.font-size: 26
(** -> **)[*].style.stroke: "#6c8ebf"

fe: Frontend {
  style.fill: "#dae8fc"
  style.stroke: "#6c8ebf"
  idgen: "idma_transfer_id_gen\n✓ 已完成 · LAT=1" {
    style.fill: "#d5e8d4"
    style.stroke: "#82b366"
  }
  desc: "desc64 ✓ LAT=0\ninst64_events ✓ LAT=0\ninst64_top ✓ E2E" {
    style.fill: "#d5e8d4"
    style.stroke: "#82b366"
  }
}

me: Midend {
  style.fill: "#dae8fc"
  style.stroke: "#6c8ebf"
  nd: "nd ✓ 逐笔=idx\nrt ✓ LAT=0\notf_transpose / otf_compute ✓\nmp 待改造" {
    style.fill: "#d5e8d4"
    style.stroke: "#82b366"
  }
}

be: Backend {
  style.fill: "#dae8fc"
  style.stroke: "#6c8ebf"
  leaf: "legalizer 系列\n✓ pow2/page · LAT=0" {
    style.fill: "#d5e8d4"
    style.stroke: "#82b366"
  }
  buf: "init_read / init_write\n✓ 已完成 · LAT=0" {
    style.fill: "#d5e8d4"
    style.stroke: "#82b366"
  }
  dfe: "dataflow_element ✓ LAT=1\nerror_handler ✓ LAT=0\nchannel_coupler ✓ LAT=1" {
    style.fill: "#d5e8d4"
    style.stroke: "#82b366"
  }
  proto: "backend_axi ✓ E2E\nAXIS / OBI / TileLink 待改造" {
    style.fill: "#d5e8d4"
    style.stroke: "#82b366"
  }
}

fe -> me: "1D 请求" {
  style.stroke-width: 2
}
me -> be: "1D 描述" {
  style.stroke-width: 2
}
```

## 目录结构

```text
idma2cpp/
├── idma/                    # git submodule（黄金 RTL，不改）
├── deps/                    # Bender 依赖 submodule（与 idma Bender.yml 对齐）
│   ├── common_cells/        #   v2.0.0-beta.3
│   ├── axi/ obi/ apb/ axi_stream/ common_verification/
├── cpp_model/               # 与 idma/src 同层次
│   ├── common/
│   │   └── bit_util.h
│   ├── backend/
│   │   ├── legalizer_pow2_splitter_cpp.h
│   │   ├── legalizer_page_splitter_cpp.h
│   │   ├── init_read_cpp.h
│   │   ├── init_write_cpp.h
│   │   ├── dataflow_element_cpp.h
│   │   ├── error_handler_cpp.h
│   │   ├── channel_coupler_cpp.h
│   │   ├── otf_transpose_cpp.h
│   │   └── otf_compute_cpp.h
│   ├── midend/
│   │   ├── nd_midend_cpp.h
│   │   └── rt_midend_cpp.h
│   ├── frontend/
│   │   ├── transfer_id_gen_cpp.h
│   │   ├── desc64/desc64_cpp.h
│   │   └── inst64/inst64_events_cpp.h
│   ├── top/
│   │   └── inst64_top_event_cpp.h
│   └── deps/
│       └── common_cells/    # [common_cells2cpp] submodule（事务级模型仓）
├── tb/                      # Verilator 对拍（24 项：23 功能 + 1 lint）
├── verif/
│   ├── common/              # ClockDriver / ManualDriver / Monitor / Scoreboard
│   ├── wrappers/            # 参数化端口展平
│   └── include/idma/        # 生成型 include（compute.svh，RDL 模板等价产物）
├── docs/                    # mkdocs 站点
├── CMakeLists.txt           # Verilator 官方 verilate()
└── .github/workflows/       # 文档 Pages + ctest
```

## 快速开始

```bash
git clone --recursive https://github.com/akkaze/idma2cpp.git
cd idma2cpp
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

```text
100% tests passed, 0 tests failed out of 24
```

## 改造路线

1. **已完成（iDMA 14 个）**：`legalizer_pow2_splitter`、`legalizer_page_splitter`、
   `init_read`、`init_write`、`transfer_id_gen`、`dataflow_element`、`error_handler`、
   `nd_midend`、`rt_midend`、`desc64_reader`、`inst64_events`、`channel_coupler`、
   `otf_transpose`、`otf_compute`。
2. **已完成（依赖仓 common_cells2cpp 7 个）**：`cc_fifo`、`cc_stream_fifo`、
   `cc_passthrough_stream_fifo`、`cc_spill_register(_flushable)`、
   `cc_stream_fifo_optimal_wrap`、`cc_fall_through_register`。
3. **已完成（顶层 E2E）**：`inst64_top` 的 Xdma → `nd_midend` → `backend_axi` → AXI
   链路，覆盖 1D、2D、ND 列表、FIFO 反压和 1-beat 短 burst，比较功能与 `done_cycle`。
4. **下一步（协议适配层）**：AXIS / OBI / TileLink 的 read/write 通道；
   现有 `backend_axi` 已覆盖 AXI-only 拓扑。
5. **下一步（midend 补全）**：`mp_split`、`mp_dist`、独立 transpose 以及
   `rt` 的多通道/多时钟变体。
6. **下一步（frontend 补全）**：desc64 的 `ar_gen_prefetch` 取指流水、生成的 `reg`
   前端（依赖 `cc_spill_register` / `cc_stream_mux` / `cc_addr_decode`）；
   `inst64_top` 的完整译码与 compute 路径仍按需建模。
7. **下一步（顶层扩展）**：`idma_generated.sv` 中其他 backend/top 组合，
   继续做端到端 `done_cycle` + checksum 对拍。

每一步的完成标准：该模块 `ctest` PASS + `mkdocs build` 无 ERROR，再进入下一模块。
