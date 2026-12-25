# 3bnd-hn 后续：启动约 1 秒横向亮线修复评估

日期：2026-12-25  
适用机器：MECHREVO WUJIE 14 / Ryzen 7 7735H / Radeon 680M（2560x1600）  
关联提交：`c223d6f`（3bnd-hn）

## 1. 现象

Apple logo 与进度条阶段约 1 秒出现一条横向亮线，随后进入桌面，桌面、Metal 加速、
硬件光标与 120 Hz 输出均正常。该现象在 2.0.1 以及 3bnd-hn 修复后都存在。

## 2. 结论：当前不必修复

**建议不改。优先级为 cosmetic，不属于功能缺陷，也不影响桌面、加速、光标或
显示器状态。**

依据：

- 仅启动 logo 阶段出现，约 1 秒，WindowServer 接管后消失；
- 3bnd-hn 的验收已确认 `RBFBHubpWrites=6457`、`RBFBAmtrSets=6455`、
  `RBFBCurState reserved=1`、`RBFBAtyShifted=Yes`，显示链路已经完整；
- 根因是已知的 DMCUB 区域位置：`rb_dmubrgn.h` 将 Apple 的 DMCUB 区域从
  4 MiB 移到 9 MiB，避开了 1920x1080 的 `0x7E9000` 启动画面；但本机
  2560x1600 的启动画面为 `0xFA0000`，9 MiB 仍落在画面内部，DAL 对 DMCUB 的
  写入就显示成一行像素；
- 移动 DMCUB 会同时影响永久 NDRV 保留区、硬件光标位置、`ATY,fb_offset`
  自动避让、DMCUB 窗口过滤与外部显示路径，属于跨模块改动；目前仅有一台
  2560x1600 机器的观测，按规则 44/45，不足以把这种 cosmetic 改动当作常规修复
  推进，且参考机和新平台都需要至少两次启动验证。

## 3. 如果后续决定修复，推荐方案

目标：DMCUB 区域不再位于 boot 画面内，且不破坏光标与 ATY 窗口的现有避让。

### 3.1 布局函数（新增共享纯函数）

在 `src/common/rb_dmubrgn.h` 增加按启动画面大小计算 DMCUB 偏移的纯函数，并在
主机测试中钉住边界：

```c
/* 1080p: 0x7E9000 -> keep 0x900000
 * 2560x1600: 0xFA0000 -> next free 1 MiB slot above the picture
 *            (must skip the cursor reservation, see 3.2)
 */
static inline uint64_t rb_dmubrgn_moved_for(uint64_t boot_bytes)
```

约束：

- `boot_bytes <= 0x00800000` 时保持 `RB_DMUBRGN_MOVED = 0x900000`，1080p 参考机
  布局不变；
- 大于 8 MiB 时，向上取整到 1 MiB，并保证区域 `[base, base + 1 MiB)` 不覆盖
  启动画面；
- 结果仍必须是 1 MiB 对齐。

### 3.2 统一三块布局

当前存在三块需要互相对齐的区域：

1. DMCUB 区域：`[dmub_base, dmub_base + 1 MiB)`
2. 硬件光标：`[cursor_off, cursor_off + 1 MiB)`
3. 显示管线的 `ATY,fb_offset`：`[aty_off, aty_off + geoAper)`

修改建议：

- `rb_cursor.h` 的 `rb_cursor_vram_off()` 改为接受/避开新的 `dmub_base`，
  或者新增一个共享的 `rb_vram_layout_for(boot_bytes)`，一次算出
  `{dmub_base, cursor_off, aty_off}`；
- `src/plugin/kern_start.cpp` 中 `rbgpu_resv_end()` 返回
  `max(dmub_base + RB_DMUBRGN_SIZE, cursor_off + RB_CUR_RESV_BYTES)`；
- `src/plugin/kern_start.cpp` 中 `intializeReservedVram` 立即数补丁写入新的
  `dmub_base`（当前是固定 `RB_DMUBRGN_MOVED`）；
- `src/fbkext/RBAMDFramebuffer.cpp` 计算 `resv_end` 时使用同一个布局函数，
  保证 `ATY,fb_offset` 自动避让到 `resv_end` 之上；
- `rb_dmubfilter.h` / `rb_dmubwsub.h` 已使用全局 `rb_dmubrgn_base`，确认它们在
  本次修改后仍从新 base 派生，不保留硬编码 9 MiB。

### 3.3 验收流程（必须全部通过才算修复）

1. `make hosttest`：为 `rb_dmubrgn_moved_for` 与布局函数新增用例，覆盖
   `1920x1080`、`2560x1600`、段边界、越界拒绝；破坏性检查必须出现 FAIL，恢复后
   重新通过。
2. `make fbkext`、`make plugin RELEASE=1`：核对 UUID 变化；`kmutil libraries -p`
   中 `SystemKernelExtensions.kc` 计数为 0；`IOGraphicsFamily` 无引用。
3. 2560x1600 机器连续 2 次启动：
   - boot logo 阶段无横向亮线；
   - `RBFBAtyShifted=Yes`（或记录新的稳定偏移）；
   - `RBFBHubpWrites > 0`、`RBFBAmtrSets > 0`；
   - `RBFBCurState reserved=1`、`RBFBCurPipe0` 正常；
   - `dmubrgn_base`、`dmubrgn_resv1/2`、`RBFBHubpWrites` 正常；
   - `system_profiler` 仍为 2560x1600 @ 120 Hz、Metal 3。
4. 1920x1080 参考机（或穿戴相同布局的验证机）复核：布局仍为 9 MiB / 16 MiB，
   无回归。
5. 外部显示路径（若机器有）与 `-rbgpudmubmove` 关闭路径分别复核。
6. 任何一步出现桌面/光标/加速回归，立即以 `-rbgpunodmubmove` 或回退构建恢复。

### 3.4 风险

- 改动触碰 DMCUB 地址映射，可能影响 DAL/DMCUB 与外部显示；
- 永久 NDRV 保留区变大可能改变其他驱动的 VRAM 分配（2 GB 机器需确认无碎片或
  高地址冲突）；
- 目前只有 n=1 的 2560x1600 观测，方案在写入代码前应先与维护者确认是否值得
  为 1 秒外观现象承担上述风险。

## 4. 最终建议

**保持现状，不在 3bnd-hn 分支继续改 DMCUB 布局。** 该问题已作为已知 cosmetic
项记录；仅当后续需要干净启动画面或更多机型出现相同现象时，才按本文方案单独立项
并完成上述验收。
