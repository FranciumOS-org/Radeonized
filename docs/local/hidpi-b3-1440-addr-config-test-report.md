# 子代理执行报告 — 1440×900 HUBP ADDR_CONFIG 受控实验

> 说明：子代理因上游免费模型限流未能启动，本任务由总指挥按同一清单代行完成。
> 未安装/加载 kext；未修改 boot-args。

## 1. 任务与阶段

- 阶段：B3 1440×900 受控实验
- 基线：`wujie14-680m` @ `358c0c4`
- 提交：`a9f3b67`
- 对应研究：`docs/local/hidpi-b3-1440-addr-config-research.md`

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `src/fbkext/RBAMDFramebufferB3.cpp` | 在 `b3ApplySlot` 且 `-rbgpufb1440diag` + 2880×1800 时写 HUBP0 `DCSURF_ADDR_CONFIG=0x21002`；`b3RestoreNative` 恢复 snapshot 中的 `hubp_addr_config` | 是（仅 HUBP0 既有 surface-config 字段，实验路径） |
| `docs/JOURNAL.md` | 3bnd-ih 记录 | 否 |

## 3. 实现说明

- 研究依据：旧分支 Linux v6.6 A 级推导要求 2880×1800 ARGB8888 线性面
  `DCSURF_ADDR_CONFIG=0x21002`，而 live 读回为 0；`SURFACE_CONFIG`/
  `TILING_CONFIG` 已一致。
- 实验只在 1440 诊断 token 开启时对 2880 slot 写 0x21002，1600 档和默认
  token 行为保持不变。
- 恢复路径写入 snapshot 的 addr config，避免实验值残留；其他写集不变。
- 未新增 OTG/PHY/链路/背光/电压写路径。

## 4. 构建与测试

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| hosttest | `make hosttest` | 全部通过 |
| fbkext 构建 | `make fbkext` | 成功 UUID `0597886C-1B98-3944-83EA-AE22C19A390C` |
| 提交 | `git commit` | `a9f3b67` |

## 5. 用户验证步骤

1. 安装新 UUID 并重启；
2. 确认 `-rbgpufb1440diag`（以及四个 B3 token）在 boot-args；
3. 选择 1440×900，随后若仍花屏，立即通过 SSH 读取：

```bash
ioreg -rl -c RBAMDFramebuffer | grep -E 'RBFBCapHubpAddrCfg|RBFBCapHubpSurfCfg|RBFBCapHubpTiling|RBFBCapIdx|RBFBCapWriteOk|RBFBCapReadbackOk|RBFBCapWhy|RBFBScaledRestores|RBFBScaledRestoreRetries'
```

预期实验判读：
- `RBFBCapHubpAddrCfg=0x21002`（135170）且若画面恢复，则实验命中；
- 若仍为 0，说明写入未生效/被硬件拒绝；
- 若为 0x21002 但画面仍花屏，则 `ADDR_CONFIG` 假说被排除。

4. 若仍冻结，重启并移除 `-rbgpufb1440diag` 回到默认安全状态。

## 6. 边界

- 1440 仍不默认启用，实验未做前不能宣称修复。
- 仅通过 `RBFBCap*` 现场值判断结果。
