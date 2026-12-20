# 对拍结果汇总

所有已改造模块的 Driver / Monitor / Scoreboard 对拍均通过。
判定条件统一为：**功能输出元组相等**，且
`resp_cycle - issue_cycle - stall == compute()` 返回值。

## 总览

| 步骤 | 模块 | latency 规则 | 激励规模 | 结果 |
|---|---|---|---|---|
| ① | `idma_legalizer_pow2_splitter` | 纯组合，0 | 12 定向 + 200 随机 = 212 笔 | PASS |
| ② | `idma_transfer_id_gen` | 寄存器输出，1 | 250 拍 / 125 笔事件 | PASS |
| ③ | `idma_legalizer_page_splitter` | 纯组合，0 | 12 定向 + 200 随机 = 212 笔 | PASS |
| ④ | `idma_init_read` | 纯组合，0 | 12 定向 + 300 随机 = 312 笔 | PASS |
| ⑤ | `idma_init_write` | 纯组合，0 | 12 定向 + 300 随机 = 312 笔 | PASS |

```text
100% tests passed, 0 tests failed out of 5
```

## 模块输出

```text
[legalizer_pow2_splitter] PASS: 212 笔输出全部一致（功能 + latency）
[transfer_id_gen] PASS: 125 笔输出全部一致（功能 + latency）
[legalizer_page_splitter] PASS: 212 笔输出全部一致（功能 + latency）
[init_read] PASS: 312 笔输出全部一致（功能 + latency）
[init_write] PASS: 312 笔输出全部一致（功能 + latency）
```

## 覆盖点

### idma_legalizer_pow2_splitter

- 对齐/非对齐地址。
- `length_larger=0/1`。
- `length=0`、长度小于字内剩余、长度大于字内剩余。
- burst 与 subword 两类最大 2 的幂。
- 200 笔随机 `addr/length/length_larger`。

### idma_transfer_id_gen

- 复位值 `next=2`、`completed=1`。
- 连续 `issue` 触发 `next` 回绕。
- 连续 `retire` 触发 `completed` 回绕。
- `issue` 与 `retire` 同拍。
- 200 拍随机脉冲。

### idma_legalizer_page_splitter

- 非 burst / burst 两种模式。
- `reduce_len=0/1`，`max_llen` 取 0、3、7。
- 页宽截到 4 KiB 上限。
- 地址跨越页边界（如 31/32、63）。
- 200 笔随机 `addr/not_bursting/reduce_len/max_llen`。

### idma_init_read

- 对齐/非对齐 `offset`、`tailer`，以及不同 `shift`。
- 全 ready、部分 lane ready、全不 ready 的 buffer 组合。
- `r_dp_valid/r_dp_ready/read_rsp_valid` 的握手组合。
- 128-bit 读数据逐 byte 直通。
- 300 笔随机激励。

### idma_init_write

- 全 lane / 部分 lane 的 buffer valid 与 mask 匹配。
- buffer 缺少 mask 所需 lane 时不发起写。
- `dp_poison=1` 时 term/strb 清零。
- `write_rsp_req_ready=0` 时保持 `write_req_valid` 但不弹出 buffer。
- 128-bit term 逐 byte 按 mask 复制。
- 300 笔随机激励。

## 复现

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

单独查看某个模块：

```bash
./build/tb_legalizer_pow2_splitter
./build/tb_transfer_id_gen
./build/tb_legalizer_page_splitter
./build/tb_init_read
./build/tb_init_write
```

## 说明

iDMA 共有 48 个 RTL 源文件。当前只完成了 5 个无外部依赖的叶子模块；
其余模块会按 [改造路线](index.md) 继续推进，未完成的模块不会出现在本页的
PASS 列表中。
