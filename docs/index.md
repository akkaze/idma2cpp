# idma2cpp · iDMA RTL → 纯 C++ 模型

把 [pulp-platform/iDMA](https://github.com/pulp-platform/iDMA) 按
[rtl2cpp](https://github.com/akkaze/rtl2cpp) 的方法改写为**纯 C++ latency 模型**：
每个模块一个 `compute()`，每个模块一套 Driver / Monitor / Scoreboard 对拍。

iDMA 以 git submodule 的形式放在 `idma/`，**黄金 RTL 不改动**；
本仓库只新增 C++ 模型、Verilator wrapper、对拍和文档。

## 当前进度

已固定上游 `iDMA v0.7.4`（`a6b1d66`）与 `common_cells v2.0.0-beta.3`（`63b7c50`）。
iDMA 共有 48 个 RTL 源文件，按"叶子优先、从内往外"推进；iDMA 自身完成 7 个模块，
另为其实际例化的 common_cells 存储家族 7 模块建立独立模型仓
[common_cells2cpp](https://github.com/akkaze/common_cells2cpp)（以 submodule 引入）：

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
| `desc64_reader`（前端描述符译码） | 描述符→1D 请求 | 0 | PASS |
| `cc_fifo` / `cc_stream_fifo` / `cc_passthrough` | 依赖存储 | 1 | PASS |
| `cc_spill_register(_flushable)` / `cc_stream_fifo_optimal` | 依赖寄存 | 1 | PASS |
| `cc_fall_through_register` | 依赖直通 | 0 | PASS |

## 事务级建模约定

存储/控制类模块的 C++ 模型 = **恒等/组合函数 + 常数延迟注解**：
握手、排队、反压等时序细节不做逐拍状态机，由顶层事件仿真器持有队列状态
（`std::deque`）并递推等待拍号。模型只承诺"结果正确 + 延迟正确"。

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
  desc: "desc64_* / inst64_*\n待改造" {
    style.fill: "#f5f5f5"
  }
}

me: Midend {
  style.fill: "#dae8fc"
  style.stroke: "#6c8ebf"
  nd: "nd / rt / mp / transpose\n待改造" {
    style.fill: "#f5f5f5"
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
  dfe: "dataflow_element ✓ LAT=1\nerror_handler ✓ LAT=0" {
    style.fill: "#d5e8d4"
    style.stroke: "#82b366"
  }
  proto: "AXI / AXIS / OBI / TileLink\n待改造" {
    style.fill: "#f5f5f5"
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
│   │   └── error_handler_cpp.h
│   ├── midend/              # 中间端（待改造）
│   ├── frontend/
│   │   ├── transfer_id_gen_cpp.h
│   │   └── desc64/ inst64/ reg/   # 待改造
│   └── deps/
│       └── common_cells/    # [common_cells2cpp] submodule（事务级模型仓）
├── tb/                      # Verilator 对拍（14 个 TB）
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
100% tests passed, 0 tests failed out of 14
```

## 改造路线

1. **已完成（iDMA 9 个）**：`legalizer_pow2_splitter`、`legalizer_page_splitter`、
   `init_read`、`init_write`（组合）、`transfer_id_gen`（计数器）、
   `dataflow_element`（缓冲）、`error_handler`（错误响应，事务级）、
   `nd_midend`（ND→1D 分解，流式）、`desc64_reader`（前端描述符译码）。
2. **已完成（依赖仓 common_cells2cpp 7 个）**：`cc_fifo`、`cc_stream_fifo`、
   `cc_passthrough_stream_fifo`、`cc_spill_register(_flushable)`、
   `cc_stream_fifo_optimal_wrap`、`cc_fall_through_register`。
3. **下一步（backend/midend/frontend 补全）**：`channel_coupler`（依赖已备齐）、
   `otf_compute` / `otf_transpose`、`rt_midend`、desc64 其余环节
   （`ar_gen_prefetch` 取指流水 / reg 前端，属总线握手层，按需建模）。
4. **协议适配层**：AXI / AXIS / OBI / TileLink 的 read/write 通道。
5. **Midend**：`rt`、`nd`、`mp_split`、`mp_dist`、`transpose`
   （依赖 `cc_popcount` / `cc_counter` / `cc_stream_arbiter` / `cc_stream_demux` /
   `cc_stream_fork`，届时按同一事务级约定补充到 common_cells2cpp）。
6. **Frontend**：`desc64` 系列、生成的 `reg` 前端
   （依赖 `cc_spill_register` / `cc_stream_mux` / `cc_addr_decode`）。
7. **顶层**：`idma_generated.sv` 中的 backend/top，做端到端 `done_cycle` + checksum 对拍。

每一步的完成标准：该模块 `ctest` PASS + `mkdocs build` 无 ERROR，再进入下一模块。
