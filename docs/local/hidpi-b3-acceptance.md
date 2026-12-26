# 总指挥验收报告 — HiDPI B3（opt-in scaled mode 实现）

日期：2026-12-26
验收对象：`docs/local/hidpi-b3-report.md` 及对应工作树实现
基线：`wujie14-680m` @ `643664f`
范围：B3 实现/静态验收；**不含实机硬件验证**。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| B3 默认边界 | 新增 `-rbgpufbscaledwrite` 是 opt-in、默认关闭，且受 `-rbgpustock`/`-rbgpuoff` 约束；B1/B2 token 仍默认关闭 | 通过 |
| 模式与集合 | `setDetailedTimings`、scaled mode ID（200+）、mode table/getter 集成均只在 B3 路径下改变状态；默认行为与 B2 相同 | 通过 |
| 硬件写范围 | 仅 HUBP viewport/pitch 与 DPP DSCL 像素路径；快照/写/读回/回滚齐全；不触碰 OTG/PHY/DP link/背光/电压；无 DSCL_UPDATE | 通过 |
| 纯层与 Linux 表 | `rb_b3.h`/`rb_dscl.h`/`rb_dscl_regs.h` 与 hosttest 对 pinned Linux v6.6 DCN3.1.2 offset/mask 做 `_Static_assert` | 通过 |
| 构建修复 | 初次 `setDetailedTimings` 栈超限（1208>1024）已改为单 slot+seen 数组并重新构建成功 | 通过 |
| 测试 | `make hosttest` 全部通过；break-it 未 armed 检查出现 `FAIL b3` 并恢复通过；`make fbkext` 成功 UUID `81F5E73F-7CC1-3D98-AB38-1D2DFD9B0EE9` | 通过 |
| 诚实边界 | 执行报告明确“不自称硬件已验证”，B3 仍需用户实机 scaled 试验 | 通过 |

## 2. 验收结论

**通过（B3 实现阶段/静态验收）。** B3 的受控缩放写入实现与纯层测试已就绪，
默认关闭不会影响当前 B1/B2 行为；但**硬件缩放行为尚未验证**。下一步必须由
用户在实机以显式 opt-in token 做 scaled 模式试验，并验证回滚与显示稳定性；
在实机验证通过前，不得宣称已支持 1440×900 等额外 HiDPI 档位。

**总指挥签名：Particle-1（总指挥） 2026-12-26**

## 3. 安全复核补记（2026-12-26，第二次核验）

第二次安全审计发现并修复了一个会导致错误 BAR5 写入的问题：初版
`RBAMDFramebufferB3.cpp` 把 `RB_DSCL_REG_SEG`（Linux BASE_IDX 2）直接当作
`blRegs` 的 dword 下标（值为 2），正确值应为 DMU segment 2 的 dword 基址
`0x34c0`（与 `blSetup()` 的 `kRbDmuSeg2Bl` 相同）。初版会写到 0x0607 等
非目标寄存器，**不可在硬件上运行**。

- 已修复为 `kB3Seg2 = 0x34c0u`（`b3ApplySlot`、`b3RestoreNative` 两处）。
- 重新验证：`make hosttest` all passed；`make fbkext` 成功，新 UUID
  `17282481-AA65-3456-B3AB-45F099F8D685`。
- 修复后写入集合仍严格限于 HUBP0 pitch/viewport 与 DPP0 DSCL 寄存器；
  未触碰 OTG/PHY/DP link/背光/电压，且仍为 opt-in（`-rbgpufbscaledwrite`）。
- 仍需按“先装新 UUID、显式 opt-in、失败即回滚”的步骤进行实机验证；
  本补记不替代运行时验收。

**安全复核签名：Particle-1（总指挥） 2026-12-26**
