# 2.0.1 完整 HiDPI 缩放档位 — 设计实现报告

日期：2026-12-25
基线：`wujie14-680m` 当前分支（3bnd-ho 完成后）
定位：在 2.0.1 上实现 IOFramebuffer detailed-timing 接口，为后续
HUBP/DPP DSCL 缩放档位提供可验证的设计；本文件不修改源码、不安装。

## 1. 设计目标与非目标

### 目标

- 实现 IOFramebuffer 的三个 detailed-timing 入口：
  `getTimingInfoForDisplayMode`、`validateDetailedTiming`、`setDetailedTimings`。
- 提供纯计算层（hosttest 可测），把 native OTG timing 转成
  `IODetailedTimingInformationV2`（0xA0），校验 OS 构造的 scaled timing。
- 分阶段交付：B1 只读返回 native V2；B2 校验/干跑（仍拒绝）；B3 再
  接入 HUBP viewport/pitch + DPP DSCL，真正安装并使用缩放模式。
- 保持当前 2560×1600、120 Hz、1280×800 HiDPI 行为不变；缩放模式 opt-in。

### 非目标

- 不把 42" 物理尺寸修复（已完成）与本功能混合。
- 不在 B3 之前写任何 DCN 寄存器。
- 不修改 OTG 时钟/PHY/DP link/背光/面板电压来伪造缩放模式。
- 不无条件让 `validateDetailedTiming` 返回成功。
- 不移植旧分支硬编码面板数据。

## 2. 当前缺口（2.0.1 源码）

当前 `src/fbkext/RBAMDFramebuffer.cpp/.hpp` 尚未实现：

- `getTimingInfoForDisplayMode`：基类拒绝，OS 找不到 detailed base；
- `validateDetailedTiming`：基类拒绝，scaled timing 无法通过 preflight；
- `setDetailedTimings`：基类拒绝，OS 无法安装新 mode；
- `kIOFBScalerInfoKey` 发布（当前 2.0.1 也没有，旧分支 Stage A 存在）；
- HUBP viewport/pitch 与 DPP DSCL 的寄存器 plan/写路径；
- 当前 `getInformationForDisplayMode()`（`:1728`）与
  `getPixelInformation()`（`:1773`）没有 per-mode backing store 概念。

已有零件：

- `src/common/rb_otg.h` `rb_otg_to_v2()`（`:143`）可将 native OTG timing
  转成 0xA0 `IODetailedTimingInformationV2`；
- `src/common/rb_hidpi.h` 的 HiDPI 半尺寸 flag；
- DDC/EDID 与物理尺寸已经闭环。

## 3. API 契约与数据结构

SDK 声明（`third_party/MacKernelSDK/Headers/IOKit/graphics/IOFramebuffer.h`）：

- `getTimingInfoForDisplayMode(IODisplayModeID, IOTimingInformation *)`
  （注释 755 附近，声明 766 行）；
- `validateDetailedTiming(void *description, IOByteCount descripSize)`
  （声明 777 行）；
- `setDetailedTimings(OSArray *array)`（声明 787 行）。

布局必须作为编译期常量与 SDK 对齐（沿用旧分支验证过的值，需在当前 SDK
重新 `static_assert`）：

- `sizeof(IOTimingInformation) == 0xa8`：
  - `appleTimingID` @ 0x00；
  - `flags` @ 0x04（`kIODetailedTimingValid = 0x80000000`）；
  - `detailedInfo.v2` @ 0x08，长度 0xa0。
- `sizeof(IODetailedTimingInformationV2) == 0xa0`：
  - `horizontalScaledInset` @ 0x0c；
  - `verticalScaledInset` @ 0x10；
  - `scalerFlags` @ 0x14；
  - `horizontalScaled` @ 0x18；
  - `verticalScaled` @ 0x1c；
  - `pixelClock` @ 0x28；
  - `horizontalActive` @ 0x40（按 SDK 结构定义并 `offsetof` 验证）。
- `IOFBDisplayModeDescription` 在当前 SDK 为 0xCC，`info` @ 0x00，
  `timingInfo` @ 0x24，`timingInfo.detailedInfo.v2` @ 0x2c；用于解析
  OS 实际传入的缓冲区（应同时接受 0xa0 与 0xcc 两种长度）。

## 4. 分阶段实现方案

### Phase 0（纯辅助层 + hosttest，无行为变化）

新增 `src/common/rb_timing.h`（freestanding，无 IOKit 头）：

- 布局常量：`RB_TIMING_INFO_SIZE 0xa8`、`RB_TIMING_INFO_V2 0x08`、
  `RB_TIME_INFO_V2_SIZE 0xa0` 等；
- 错误码（每个拒绝原因独立，不复用）：
  - `RB_TIMING_OK=0`、
  - `E_ARGS`（空指针/长度错误）、
  - `E_NOT_ARMED`、`E_NO_BASE`（未捕获 native V2）、
  - `E_MODE`（非 native/未知 mode）、
  - `E_CONVERT`（OTG→V2 失败）、
  - `E_SCALED_FIELD`（base 字段不一致）、
  - `E_SCALED_RANGE`（scaled 尺寸/时钟越界）、
  - `E_NO_SCALER`（B1/B2 阶段无硬件写路径）。
- 纯函数：
  - `rb_timing_refusal(armed, ready, nativeMode)`；
  - `rb_timing_fill(armed, ready, nativeMode, v2, info, infoSize, modeId)`；
  - `rb_timing_check_scaled(baseV2, requested, reqSize, limits)`；
  - `rb_timing_err_code(...)`。

新增 `tools/hosttest/timing_test.c` 并注册到 Makefile 与 hosttest 主入口：

- 正常 native V2 填充、modeId 写入、flags=valid；
- 空指针、0xa8 以外的长度、未 armed、无 base、非 native mode 各自不同错误码；
- V2 各字段偏移边界；
- scaled 检查：允许 `horizontalScaled/verticalScaled`、insets、scalerFlags、
  `__reservedA`（mode ID）变化；任何 base 字段（active/blank/sync/pixelClock 等）
  变化必须拒绝；
- scaled 维度为 0、超出 5120×3200、小于 native 尺寸（或不允许的缩放方向）、
  超过比例边界拒绝；成功 case 返回固定 allowed 结构；
- 失败时输出 buffer 不被修改。

验收：`make hosttest` 全通过；break-it 每个检查都要真实 FAIL；不碰
RBAMDFramebuffer 的任何行为寄存器。

### Phase 1（B1：native V2 只读）

`RBAMDFramebuffer`：

- `start()` 在 BAR5/OTG 可用后捕获一次 native OTG timing；调用
  `rb_otg_to_v2()` 生成 `nativeV2[0xa0]`，仅在 token（建议
  `-rbgpufbtiming`，默认 off）开启时执行；发布 `RBFBTimingArmed/Ready/Why/
  Asks/Valid` 等诊断。
- 仅允许 native mode 返回 detailed V2；其他 mode 返回
  `kIODetailedTimingValid` 清除（或按旧分支 B1 的拒绝码）。
- 不写 HUBP/DPP/OTG；不改 mode list。

验收（boot）：

- `RBFBTimingAsks > 0`、`RBFBTimingValid > 0`、`RBFBTimingWhy=0`；
- 模式列表与现有 7 档 2560×1600 完全相同，没有新 scaled 档；
- `RBFBScaledWrites=0`，`RBFBAty*`/`RBFBHubpWrites`/`RBFBCurState` 无回归；
- 关闭 token 时所有新路径不执行，行为与当前 2.0.1 一致。

### Phase 2（B2：validate 干跑，不写）

- 实现 `validateDetailedTiming`：解析 0xa0/0xcc，调用
  `rb_timing_check_scaled()`；B2 阶段无论校验结果都返回
  `kIOReturnUnsupported`（或按设计返回成功之前必须满足“硬件计划完整”，
  建议先保持 unsupported），并发布 `RBFBValidateCalls/Refused/Why`。
- 接受并记录 OS 实际传入的 scaled V2 字段；不安装 mode（因为
  `setDetailedTimings` 仍返回 unsupported）。
- 可通过 `-rbgpufbscaledtiming` / `-rbgpufbscaler` 控制是否让 OS 走到 preflight；
  这些 token 只控制观察，不授权写寄存器。

验收：`RBFBValidateCalls>0`；参数错误/scaled 字段越界/base 不一致各有独立
拒绝码；模式列表不变；无新 mode、无写寄存器；当前 120Hz 与 HiDPI 1280x800
保持。

### Phase 3（B3：真实缩放，按 1440×900 → 更多档）

只有在 Phase 1/2 的证据链、DPP DSCL 寄存器来源与原子更新方案都完成后：

1. **寄存器 plan 层**（纯计算、hosttest）：
   - HUBP：viewport start/dimension、surface pitch/address 相关字段
     （DCSURF_PRI_VIEWPORT_START/DIMENSION、SURFACE_PITCH、PRIMARY_SURFACE_ADDRESS）；
   - DPP DSCL：`MPC_SIZE`、`SCL_MODE`、`SCL_TAP_CONTROL`、
     `SCL_HORZ/VERT_FILTER_SCALE_RATIO`、`SCL_HORZ/VERT_FILTER_INIT`、
     `SCL_COEF_RAM_*`、`RECOUT_START/SIZE`、LB/filter 表；
   - 字段 mask/offset 必须来自 `third_party/linux-ref` 中固定的 Linux v6.6
     DCN 3.1.2 表，并在 hosttest 中断言；不得凭记忆。
2. **写入层**：读旧值、保存、写、读回；失败恢复旧值；返回
   `kIOReturnSuccess` 仅在读回与 plan 一致时。
3. **setDetailedTimings**：接收 OSArray，逐个 OSDATA 校验后保留；分配
   mode ID；加入内部 scaled mode 表。任何一项失败整个调用拒绝，不改变现有表。
4. **模式表与 getters**：
   - `getDisplayModeCount/getDisplayModes` 包含新增 scaled IDs；
   - `getInformationForDisplayMode` 对新 mode 返回正确的逻辑 nominal 尺寸、
     refresh、flags；backing raster 由 `getPixelInformation` 返回
     （例如 1440×900 逻辑 / 2880×1800 backing）；具体字段需以
     `CGDisplayCopyAllDisplayModes` 实测确认后再固化；
   - 不改变现有 2560×1600/1280×800 的行为。
5. **切换同步**：在 vblank/现有 VBL retire 路径上原子提交 HUBP+DPP plan；
   必须证明不会撕裂/黑屏；否则停止在 B2。
6. **回滚**：选到 scaled mode 时任一步失败自动回到 native；关闭 token
   重启也可恢复；绝不把失败状态留给下一次启动。

### 4.1 关键硬性规则

- B1/B2 不写任何 DCN 寄存器；B3 只允许像素数据路径（HUBP/DPP DSCL），
  不得触碰 OTG/PHY/DP link/背光/电压。
- 没有 linux-ref 字段来源不写 bit；所有新写入有保存/读回/回滚。
- 默认保持 native；缩放档必须 opt-in；失败路径必须回到修复前行为。
- 不得用 `validateDetailedTiming` 无条件 success 伪装支持；不得改 OTG 时钟
  伪造 scaled mode。
- 旧的 42" 修复、3bnd-hn ATY/光标修复、3bnd-ho 物理尺寸修复均不在本设计
  范围内作改动。

## 5. 未知项（写代码前必须解决）

1. 当前 Tahoe 26.7.3 的 IOFramebuffer 三个回调的实际调用顺序与传参布局；
2. `IOFBDisplayModeDescription` 与 `IODetailedTimingInformationV2` 在
   运行时传入的长度是 0xa0 还是 0xcc（需要 boot 计数器验证）；
3. `getInformationForDisplayMode` / `getPixelInformation` 对 scaled/backing
   尺寸的精确期望（需用 `CGDisplayCopyAllDisplayModes` 实测反推）；
4. DCN3.1.2 DPP DSCL 是否在 Rembrandt 680M 上可用及可编程上限
   （先核验 linux-ref 表与实际寄存器读回）；
5. HUBP/DPP 写入的 vblank 原子性、回滚可靠性；
6. 2880×1800 / 3200×2000 / 3840×2400 backing 的系统内存与渲染性能边界。

任何未知项未闭合前不进入代码实现；先做 Phase 0/1 的只读/干跑
验证，保留 native 模式与现有 1280×800 HiDPI。
