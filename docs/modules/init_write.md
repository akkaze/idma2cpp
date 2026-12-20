# 步骤 ⑤ · idma_init_write（纯组合）

> RTL：`idma/src/backend/idma_init_write.sv`
> C++：`cpp_model/backend/init_write_cpp.h`

## RTL 功能

把 datapath buffer 接到 INIT 写通道：

- 根据 `offset/tailer` 生成 16 lane 写 mask。
- `ready_to_write = write_meta_valid & w_dp_valid &
  ((buffer_out_valid & mask_out) == mask_out) & (buffer_out_valid != 0)`：
  只有 mask 选中的 lane 全部有数据时才发起写。
- `write_happening = ready_to_write & write_rsp_i.req_ready` 同时推进 buffer 弹出、
  `w_dp_ready_o` 和 `write_meta_ready_o`。
- `MaskInvalidData=1` 时，把 mask 未选中的字节清零，写入 `req_chan.term`，
  同时输出 `req_chan.strb = mask_out`；`dp_poison_i` 时 term/strb 全 0。
- `w_chan_valid/ready/first`、`write_req_o.rsp_ready` 直接由握手信号导出。

纯组合，无时序状态。

```d2
direction: down
**.style.font-size: 26
(** -> **)[*].style.font-size: 26
(** -> **)[*].style.stroke: "#6c8ebf"

req: "w_dp_req\noffset/tailer" {shape: oval; style.fill: "#dae8fc"}
meta: "write_meta\ncfg/id/term/strb" {shape: oval; style.fill: "#dae8fc"}
buf: "buffer_out\n数据 + valid" {shape: oval; style.fill: "#dae8fc"}
mask: "mask 生成\nready_to_write" {style.fill: "#fff2cc"; style.stroke: "#d6b656"}
wr: "写请求\nterm/strb" {shape: oval; style.fill: "#d5e8d4"; style.stroke: "#82b366"}
pop: "buffer 弹出\nready/offer/consumed" {shape: oval; style.fill: "#d5e8d4"; style.stroke: "#82b366"}

req -> mask {style.stroke-width: 2}
buf -> mask {style.stroke-width: 2}
mask -> wr {style.stroke-width: 2}
meta -> wr {style.stroke-width: 2}
mask -> pop {style.stroke-width: 2}
```

## C++ 模型

```cpp
int compute(const inputs& i, outputs& o) const
{
    const uint16_t low_mask = (uint16_t)(0xFFFFu << (i.w_dp_offset & 0xFu));
    const uint16_t tail_mask = (i.w_dp_tailer != 0)
        ? (uint16_t)(0xFFFFu >> ((StrbWidth - i.w_dp_tailer) & 0x1Fu))
        : (uint16_t)0xFFFFu;
    const uint16_t mask_out = low_mask & tail_mask;

    const bool ready_to_write =
        i.write_meta_valid && i.w_dp_valid &&
        ((i.buffer_out_valid & mask_out) == mask_out) &&
        (i.buffer_out_valid != 0);
    const bool write_happening = ready_to_write && i.write_rsp_req_ready;

    o.buffer_out_ready = write_happening ? mask_out : 0;
    o.write_req_valid  = ready_to_write;
    // ... term 逐 byte 按 mask 复制，strb = mask_out
    return LAT;
}
```

- `term` 是 128-bit，TB 拆成 `write_req_term_lo/hi` 两个 64-bit 输出。
- `buffer_out` 的 16 字节数据拆成 `buffer_out_lo/hi` 输入。
- `dp_poison_i=1` 时 term/strb 清零，与 RTL 一致。

## latency 推导

纯组合 ⇒ **LAT = 0**。TB 同拍驱动、同拍采样。

## Driver / Monitor / Scoreboard

| 角色 | 组件 | 行为 |
|---|---|---|
| Driver | `ManualDriver` | 驱动 `w_dp_* / write_meta_* / write_rsp_* / buffer_out_*` |
| Monitor | `Monitor` | 同拍采样 17 个输出 |
| Scoreboard | `Scoreboard<...>` | 输出元组整体相等 + `LAT=0` |

## 对拍结果

- 定向 12 笔 + 随机 300 笔，共 **312 笔**
- `PASS: 312 笔输出全部一致（功能 + latency）`

数值汇总见 [对拍结果](../verification.md)。
