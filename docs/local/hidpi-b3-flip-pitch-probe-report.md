# 子代理执行报告 — 只读 flip pitch 探针（3bnd-ii）

> 说明：子代理因上游免费模型限流未能启动，本任务由总指挥按同一清单代行完成。
> 未安装/加载 kext；未修改 boot-args；无硬件寄存器写。

## 1. 任务与阶段

- 阶段：B3 1440×900 IOSurface 行距调查
- 基线：`wujie14-680m` @ `db8ee68`
- 实现提交：`134199f`
- 对应研究：`docs/local/hidpi-b3-1440-surface-research.md`

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `src/fbkext/RBAMDFramebuffer.hpp` | 新增 `amtrFlipPitch/PitchExp/PitchSets/PitchBad` 探针字段 | 否 |
| `src/fbkext/RBAMDFramebuffer.cpp` | 在 `setAttribute('amtr')` 已取得 `_AMD_PIPE_FLIP` 指针处读取 `flip+0x14`（资源 pitch），期望值为当前 scaled slot 的 backing 宽度，否则 `geoW`；累计 mismatch | 否（只读） |
| `src/fbkext/RBAMDFramebufferVBL.cpp` | 发布 `RBFBAmtrFlipPitch/Exp/Sets/Bad` | 否 |
| `docs/JOURNAL.md` | 3bnd-ii 记录 | 否 |

## 3. 实现说明

- `_AMD_PIPE_FLIP + 0x14` 是旧的只读报告确认的像素行距字段；本次探针只读，
  不写任何寄存器。
- 读到资源 pitch 后保存为 `RBFBAmtrFlipPitch`，并比较当前期望宽度
  （scaledActive 时用 `scaledSlots[idx].scaled_w`，否则 `geoW`），不一致时
  增加 `RBFBAmtrFlipPitchBad`。
- 首次 flip 捕获逻辑不变；探针在每次已捕获 flip 时读取，无需再次采样 blob。

## 4. 构建与测试

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| hosttest | `make hosttest` | 全部通过 |
| fbkext 构建 | `make fbkext` | 成功 UUID `83AEA7DA-2BF4-3E4A-8124-C09FEC58AD3F` |
| 提交 | `git commit` | `134199f` |

## 5. 用户验证步骤

1. 安装新 UUID 并重启（当前 default 仅 1600×1000 档；如需复现 1440，再加
   `-rbgpufb1440diag`）。
2. 在 1440 花屏时/1600 正常时读取：

```bash
ioreg -rl -c RBAMDFramebuffer | grep -E 'RBFBAmtrFlipPitch|RBFBAmtrFlipPitchExp|RBFBAmtrFlipPitchSets|RBFBAmtrFlipPitchBad|RBFBScaledActiveIdx'
```

判读：
- 1600 档 `PitchExp=3200`；若 `FlipPitch=3200` 说明实际翻转面行距正确；
- 1440 档 `PitchExp=2880`；若 `FlipPitch=2880` 则行距假说排除，若为
  `2560`/`1920` 等则说明 WindowServer 没有按 2880 面重建，回到实际面几何；
- `PitchSets=0` 表示未捕获到 flip，不能作为结论。

## 6. 边界

- 1440 仍默认禁用；探针只读、不改变显示行为。
- 未验证当前新 UUID；下一步需安装后实际读数。
