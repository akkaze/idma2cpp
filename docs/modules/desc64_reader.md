# 步骤 ⑨ · desc64 前端（DMA 描述符译码）

> RTL：`idma/src/frontend/desc64/idma_desc64_{reader,reshaper}.sv`（AddrWidth=64、DataWidth=64）
> C++：`cpp_model/frontend/desc64/desc64_cpp.h`
> wrapper：`verif/wrappers/desc64_reader_wrap.sv`

## RTL 功能

描述符（256 bit = 4 个 64-bit beat）→ 1D 请求的译码链：

```d2
direction: right
**.style.font-size: 24
(** -> **)[*].style.font-size: 24
(** -> **)[*].style.stroke: "#6c8ebf"

r: "AXI R 通道\n4 beat 数据流" {shape: oval; style.fill: "#dae8fc"}
reader: "idma_desc64_reader\n拼装 256-bit 描述符" {style.fill: "#fff2cc"; style.stroke: "#d6b656"}
reshape: "idma_desc64_reshaper\n字段译码" {style.fill: "#fff2cc"; style.stroke: "#d6b656"}
req: "idma_req\n+ next_addr + do_irq" {shape: oval; style.fill: "#d5e8d4"; style.stroke: "#82b366"}

r -> reader {style.stroke-width: 2}
reader -> reshape {style.stroke-width: 2}
reshape -> req {style.stroke-width: 2}
```

描述符布局：`{flags[31:0], length[31:0], next[63:0], src_addr[63:0], dest_addr[63:0]}`。
译码：req{length/src/dst + opt{axi_id=flags[23:16]、burst/cache/decouple/reduce_len
各标志位}}、next_addr=next（链式遍历指针）、do_irq=flags[0]。

## C++ 模型（事务级）

```cpp
int compute(const descriptor& d, out& o) const;   // 译码，LAT=0（组合于最后 beat）
static descriptor from_beats(b0, b1, b2, b3);     // 4 beat 组装
walk_chain(start_addr, mem);                      // 链式遍历（next 到 DESC64_LAST 止）
```

- **LAT=0**：请求在最后一个 R beat 同拍组合可见。
- 取指 AR 流水、回写、APB 寄存器层、IRQ FIFO 属总线握手细节，归顶层事件
  仿真器编排；本模型只承诺译码功能与延迟。

## Driver / Monitor / Scoreboard

| 角色 | 组件 | 行为 |
|---|---|---|
| Driver | `MakeDriver` | 5 个描述符 × 4 beat 背靠背（flags 覆盖 irq/burst/cache/decouple/reduce_len） |
| Monitor | `MakeMonitor` | req 握手拍采样 14 字段元组；do_irq/next_addr 在各自 valid 拍直接核对并计错 |
| Scoreboard | `Scoreboard` | 元组整体相等（src/dst/next 全 64 位）+ LAT=0（同拍） |

## 对拍结果

- 5 个描述符全字段译码 + 中间拍 valid/锁存核对，**PASS**。
- 元组包含 `dst_reduce_len`，地址高位非零，避免只比较低 32 位造成漏检。
