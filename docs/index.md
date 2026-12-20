# idma2cpp · iDMA RTL → 纯 C++ 模型

把 [pulp-platform/iDMA](https://github.com/pulp-platform/iDMA) 按
[rtl2cpp](https://github.com/akkaze/rtl2cpp) 的方法改写为**纯 C++ latency 模型**：
每个模块一个 `compute()`，每个模块一套 Driver / Monitor / Scoreboard 对拍。

iDMA 以 git submodule 的形式放在 `idma/`，**黄金 RTL 不改动**；
本仓库只新增 C++ 模型、Verilator wrapper、对拍和文档。

## 当前进度

已固定上游 `iDMA v0.7.4`（`a6b1d66`）。iDMA 共有 48 个 RTL 源文件，
按“叶子优先、从内往外”推进；当前完成 5 个无外部依赖的叶子：

| 模块 | 类型 | latency | 状态 |
|---|---|---|---|
| `idma_legalizer_pow2_splitter` | 纯组合 | 0 | PASS |
| `idma_transfer_id_gen` | 计数器 | 1 | PASS |
| `idma_legalizer_page_splitter` | 纯组合 | 0 | PASS |
| `idma_init_read` | 纯组合 | 0 | PASS |
| `idma_init_write` | 纯组合 | 0 | PASS |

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
  dfe: "dataflow_element / error_handler\n待改造" {
    style.fill: "#f5f5f5"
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
├── cpp_model/               # 与 idma/src 同层次
│   ├── common/
│   │   └── bit_util.h
│   ├── backend/
│   │   ├── legalizer_pow2_splitter_cpp.h
│   │   ├── legalizer_page_splitter_cpp.h
│   │   ├── init_read_cpp.h
│   │   └── init_write_cpp.h
│   ├── midend/              # 中间端（待改造）
│   └── frontend/
│       ├── transfer_id_gen_cpp.h
│       ├── desc64/          # 待改造
│       ├── inst64/          # 待改造
│       └── reg/             # 待改造
├── tb/                      # Verilator 对拍
│   ├── tb_legalizer_pow2_splitter.cpp
│   ├── tb_legalizer_page_splitter.cpp
│   ├── tb_transfer_id_gen.cpp
│   ├── tb_init_read.cpp
│   └── tb_init_write.cpp
├── verif/
│   ├── common/              # ClockDriver / ManualDriver / Monitor / Scoreboard
│   └── wrappers/            # 参数化端口展平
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
100% tests passed, 0 tests failed out of 5
```

## 改造路线

1. **已完成**：`legalizer_pow2_splitter`、`legalizer_page_splitter`、
   `init_read`、`init_write`（组合）、`transfer_id_gen`（计数器）。
2. **下一步（backend 叶子）**：`dataflow_element`、`error_handler`。
3. **协议适配层**：AXI / AXIS / OBI / TileLink 的 read/write 通道。
4. **Midend**：`rt`、`nd`、`mp_split`、`mp_dist`、`transpose`。
5. **Frontend**：`desc64` 系列、生成的 `reg` 前端。
6. **顶层**：`idma_generated.sv` 中的 backend/top，做端到端 `done_cycle` + checksum 对拍。

每一步的完成标准：该模块 `ctest` PASS + `mkdocs build` 无 ERROR，再进入下一模块。
