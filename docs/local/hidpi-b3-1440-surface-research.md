# 子代理研究报告 — 1440×900 B3 花屏：WindowServer/IOSurface 行距与布局核查

> 日期：2026-12-27　分支：`wujie14-680m`　HEAD：`457c414`
> 性质：**只读研究**。未切模式、未安装/加载 kext、未 sudo、未改 boot-args、
> 未修改源码、未 commit；唯一写入为本报告。
> 范围：2880×1800 `IOSurface` backing 的 stride/pitch、pixel format、tiling、
> surface address 是否能与驱动期望对齐；1600×1000 对照；下一步最小只读探针。

## 1. 结论摘要

| 项 | 1440×900 / 2880×1800 | 1600×1000 / 3200×2000 | 判定 |
|---|---|---|---|
| 驱动 `getPixelInformation` 行距 | `2880*4 = 11520` | `3200*4 = 12800` | 源码确定；**11520 与旧分支静态 IOSurface 创建行距一致**（创建字典级 A，旧分支） |
| HUBP pitch（写入/回读） | `2879 = (2880-1)` | `3199 = (3200-1)` | 与模式宽度严格一致；当前 1600 现场已读回一致 |
| HUBP `SURFACE_CONFIG` | `8`（ARGB8888，ROT/MIRROR=0） | `8` | 一致；format 非差异 |
| HUBP `TILING_CONFIG` | `128 = 0x80`（SW_MODE=0 线性，DIM_TYPE=1） | `128 = 0x80` | 写入字段一致；**不是“128B tiling”**，SW_MODE=0 |
| HUBP `ADDR_CONFIG` | 上轮实验已写 `0x21002` 仍花屏 | 0 | 已被实验排除（本轮不重开） |
| IOSurface 创建参数 | Width=2880，Height=1800，4bpp，BytesPerRow=11520，对齐高 1808 | Width=3200，Height=2000，4bpp，BytesPerRow=12800 | 旧分支 `_CD_IOSurfaceCreate` 静态证据；**本机当前运行时不可见** |
| 实际翻转资源 pitch（`_AMD_PIPE_FLIP+0x14`） | **UNKNOWN（未现场量到）** | 旧分支同法测得原生为 1920 | 链路中唯一未闭合的“实际分配行距”读数 |
| IOSurface tiling / 真实 surface addr | **UNKNOWN** | **UNKNOWN** | 公共/注册表接口均不暴露 |

**核心判断**：从已有最强的静态证据看，**2880×1800 的 IOSurface 创建行距
就是 11520B，布局为线性（线性为 B 级推论），与驱动期望值一致，未发现行距
生成公式层面的错配**；但 `getPixelInformation` 的行距只是“供出值”，
WindowServer 实际翻转资源的行距/地址只能通过 `_AMD_PIPE_FLIP` 事务读取，
而当前驱动只读地址（`flip+0x08`）、**不读 pitch（`flip+0x14`）**，因此
**“实际翻转面是否按 11520 建面并复用”仍是 UNKNOWN**。这是下一步最值得补的
一个只读读数，而不是继续改寄存器。

## 2. 本轮只读现场（当前 1600×1000 状态）

运行环境时间：2026-12-27 晚间；1440 已禁用，`-rbgpufb1440diag` 未加载。

```text
CMake/CG: modeset 当前行
* id=200  1600x1000 px 3200x2000 @ 120.000 Hz flags=0x3
  （模式表无 1440 行；RBFBScaledCount=1，RBFBScaledDiag1440=No）
system_profiler: Resolution 3200 x 2000, UI Looks like 1600 x 1000 @120Hz,
                 Framebuffer Depth 24-Bit Color (ARGB8888)

驱动 ioreg（RBAMDFramebuffer）：
RBFBScaledActive        = Yes
RBFBScaledActiveIdx     = 0        # 当前无 diag 时 index 0 = 3200x2000
RBFBScaledId0           = 200
RBFBCurRaw              = raw=2532,1236 scaled=1 active=3200x2000 scan=2560x1600
RBFBCapValid            = 1
RBFBCapIdx              = 0
RBFBCapPitch            = 3199
RBFBCapPlanHubpPitch    = 3199
RBFBCapHubpSurfCfg      = 8
RBFBCapHubpTiling       = 128
RBFBCapHubpAddrCfg      = 0
RBFBCapWriteOk          = 1
RBFBCapReadbackOk       = 1
RBFBCapWhy              = 0
RBFBHubpPitch           = 2559       # 启动种子（native 2560 宽），不是当前 scaled pitch
RBFBHubpLast            = 动态变化（现场两次读数不同）
RBFBHubpReadback        = 0xf41002a000
RBFBHubpOrig            = 0xf400000000
RBFBGeoPitchPx          = 2560
RBFBGeoRow              = 10240
RBFBGeoRowSrc           = 1
```

> 注意：`RBFBHubpPitch=2559` 与 `RBFBGeoRow=10240` 是 start 期 native 种子；
> 当前 1600 scaled 的活动 pitch 证据是 `RBFBCapPitch=3199`。这与旧分支
> `b3-pool-format-report.md` §3.3 的提醒一致，不能用种子值判断 detailed 面。

### 2.1 公共接口与 IOSurface 可见性

- `ioreg -r -c IOSurface`：**0 条实例**。`IOSurfaceRoot` 存在，但只有
  `IOSurfaceRootUserClient`（其中一条 `IOUserClientCreator = "pid 207, WindowServer"`），
  **没有任何 IOSurface 的 Width/Height/BytesPerRow/PixelFormat/tiling/address 属性**。
- `ioreg -r -c IOAccelerator`：可见 21 个
  `AMDRadeonX6000_AMDAccelSurface` 节点，均只带 `IOUserClientCreator = pid 207, WindowServer`，
  `SurfaceList = ()`，**没有逐面几何/地址属性**。
- `log show --last 15m --predicate 'processImagePath CONTAINS "WindowServer"'`：
  命令可执行，最近日志只有 BackBoard/SkyLight 常规事件，**无 IOSurface 行距/
  tiling/surface 分配布局记录**；不能依赖统一日志取证。
- CG 公共模式接口只给 `width/height/pixelWidth/pixelHeight/refresh/flags`；
  **不提供 `bytesPerRow`、pixelFormat 之外的 surface layout、tiling、地址**。
  当前 `modeset` 输出已验证 `pixelWidth=3200`，但这是 1600 档，不是 1440。

因此，**WindowServer 2880×1800 面的实际 stride/pitch、tiling、surface addr
在当前运行时全部无法通过公共 API 读出**。

## 3. 驱动期望值与当前实现（源码证据）

- `RBAMDFramebuffer.cpp:2144-2171` `getPixelInformation`：
  - scaled 分支：`bytesPerRow = scaledSlots[sidx].scaled_w * 4u`，
    `activeWidth/activeHeight = scaled_w/scaled_h`；
  - 2880×1800 → **11520 B/行**、active 2880×1800；
  - 3200×2000 → **12800 B/行**、active 3200×2000；
  - `bitsPerPixel=32`、`pixelType=kIORGBDirectPixels`、`componentCount=3`、
    `bitsPerComponent=8`、`pixelFormat=IO32BitDirectPixels`（ARGB8888）。
- `RBAMDFramebufferB3.cpp` 的 B3 写入集只写 HUBP pitch/viewport 与 DPP0 DSCL
  （以及 `-rbgpufb1440diag` 下额外写 `DCSURF_ADDR_CONFIG=0x21002` 的实验分支）；
  **B3 不写 surface address，也不创建/查询 IOSurface**。
- 当前 1440 诊断现场（历史 boot，见
  `docs/local/hidpi-b3-1440-diag-runtime-report.md`）：
  - `RBFBCapPlanHubpPitch = RBFBCapPitch = 2879`；
  - `RBFBCapHubpSurfCfg = 8`；`RBFBCapHubpTiling = 128`；
  - `RBFBCapHubpAddrCfg = 0`（后续实验写入 `0x21002` 已排除）；
  - `WriteOk=1`、`ReadbackOk=1`、`Why=0`；Plan/Actual DSCL 逐项一致。
  - 该次采集的 `RBFBCap*` 键中**没有 surface address 字段**（当前 `b3Publish()`
    也未发布地址），所以历史 1440 面地址无现场记录。

## 4. 与 1600×1000 的尺寸相关差异

用 4bpp、行距按 `width*4`、IOSurface 宽/高 16 对齐计算：

| 指标 | 2880×1800 | 3200×2000 | 2560×1600（native） |
|---|---:|---:|---:|
| bytesPerRow | 11520 | 12800 | 10240 |
| 行距 / 128B | 90（整除） | 100（整除） | 80（整除） |
| 行距 / 256B | 45（整除） | 50（整除） | 40（整除） |
| 行距 / 512B | **22.5（不整除）** | 25（整除） | 20（整除） |
| 宽度 / 128px | **22.5（不整除，余 64px）** | 25（整除） | 20（整除） |
| `(height+15)&~15` | **1808** | 2000 | 1600 |
| 创建 AllocSize = 行距×对齐高 | **20,828,160** (`%4096=0`) | 25,600,000 (`%4096=0`) | 16,384,000 (`%4096=0`) |
| 单帧有效字节 = 行距×高 | 20,736,000 (`%4096=2048`) | 25,600,000 (`%4096=0`) | 16,384,000 (`%4096=0`) |
| HUBP pitch = width-1 | 2879 (`0xb3f`) | 3199 (`0xc7f`) | 2559 (`0x9ff`) |

观察：

1. **两者都满足 128B、256B 行距对齐**；2880 仅不满足 512B 行距/128px 宽度
   对齐。没有找到 HUBP 线性扫描要求 512B（或 128px）对齐的成文证据；
   旧分支 `b3-hubp-tiling-report.md` 还给出“tiling 写入字段与尺寸无关、线性
   面 SW_MODE=0/DIM_TYPE=1 对 1920/2880 同值”的 A 级推导。因此 **11520 行距
   本身不是已证实的对齐违规**，但 512B/128px 差异值得在下一步探针中确认。
2. 2880×1800 的 **高度 1800 不是 16 的倍数**，旧分支静态链显示创建时
   `PlaneHeight` 会向上对齐到 1808，`AllocSize` 取 11520×1808，恰好 4096 对齐；
   3200×2000 则无高度 padding。**padding 只影响分配大小，不改变逐行 pitch**。
3. HUBP 的 `RBFBCapPitch` 是 `width-1` 编码：2879/3199 都严格等于模式宽度-1，
   说明 B3 的 pitch 字与驱动声明的模式宽度自洽；当前 1600 现场已由
   `RBFBCapPitch=3199` 验证过该链路。

## 5. 旧分支静态证据逐条对照

旧分支目录：`/Users/monoku/Desktop/Radeonized copy/docs/local/`

### 5.1 `b3-pool-format-report.md`（以及 `acceptance-b3-pool-format.md`）

- §2.5 对 `_CD_IOSurfaceCreate`（CoreDisplay `0x3F7408`，1534 行全文）的解码：
  - 创建字典显式设置 `IOSurfaceWidth`、`IOSurfaceHeight`、`IOSurfacePixelFormat`、
    `IOSurfaceCacheMode=0`、`IOSurfaceBytesPerElement=4`、`IOSurfaceBytesPerRow`、
    `IOSurfaceAllocSize` 等；
  - 行距算术：`align16(2880)=2880` → `2880×4=11520` →
    `IOSurfaceAlignProperty` → 再 `align256` → **11520**；
  - 宽/高各做 16 对齐：`align16(1800)=1808`，`AllocSize` 按对齐高计算；
  - 24 个字典键全命名后**无 tiling/压缩/swizzle 键**（A 级缺席），
    因此创建参数级布局为线性（B 级；IOSurface 分配器内部最终布局仍为
    UNKNOWN 缺环）。
- 其结论原文：**“2880 面行距 = 11520B 成立（A 公式行 + B 取支）”**；
  **“表面布局线性成立（B 级）”**；池面与 PI 的 11520 数值一致，但
  **分配源是 nominal 宽×4，PI 是驱动常量×4，二者因果独立**。
- §3.3 同时明确：ioreg 只有 start 期种子 `RBFBHubpPitch=2559`、`RBFBHubpTiling=128`，
  **无 detailed 面/池面的行距发布键，也无 IOSurface 属性面**。

### 5.2 `b3-flip-pitch-report.md`

- 这是与本题最直接相关的未闭合环：
  - 事务 `_AMD_PIPE_FLIP` 的 `+0x14` 字段由资源行距商填装，单位像素；
    `getPixelInformation` 报 11520 只是“我方供值”，
    **WindowServer 是否按该值在切换时重建面，还是复用 native 面，静态不可分**。
  - 旧分支明确指出当前驱动热路径只读 `flip+0x08` 地址，**从不读 `flip+0x14`**；
    实际详细翻转时的 `+0x14` 值在本轮之前是 UNKNOWN，
    并在 §5.1 给出了只读发布键的明确建议（`RBFBAmtrFlipPitch` 等）。
  - 旧分支同法测得原生翻转 `+0x14 = 1920`（与 1920 宽、4bpp 自洽），
    这支持“该字段确为像素行距”的 B 级判断。
- 该报告的只读探针设计（方向仍适用于本轮）：
  - 在 `setAttribute('amtr')` 已取得 `flip` 指针处、或 `hubpPoll` 的 flip 读取处，
    读取 `flip+0x14`，发布 `RBFBAmtrFlipPitch`、`RBFBAmtrFlipPitchSets`、
    `RBFBAmtrFlipPitchBad`（`detailedActive && pitchPx != 期望宽度` 计数）；
  - 不写任何寄存器、不阻塞、不分配；只读后判断：
    `==2880` 说明表面已按 1440 重建、行距排除；`==1920`/其他值说明
    表面未重建或行距不同，花屏候选回到“实际面几何”。

### 5.3 `b3-hubp-tiling-report.md`（以及 `acceptance-b3-hubp-tiling.md`）

- A 级 Linux v6.6 推导：2880×1800 ARGB8888 线性面的
  `DCSURF_TILING_CONFIG` 写入字段为 `SW_MODE=0`、`META_LINEAR=0`、
  `PIPE_ALIGNED=0`；与 live `0x80` 的写入字段一致（`DIM_TYPE=1` 保留）。
  `SURFACE_CONFIG=8` 与 ARGB8888 需求一致。
- 该报告同时说明：`ADDR_CONFIG` 需求 `0x21002` 与 live 0 有字面差，
  但**因果仅为 C 级**；其后运行时的 1440 ADDR_CONFIG 实验已写入 0x21002
  仍花屏，所以该字已排除（见
  `docs/local/hidpi-b3-1440-addr-config-result-report.md`）。
- **不能把 `RBFBCapHubpTiling=128` 误读为“128B tiling”**：
  `0x80` 的位域是 `SW_MODE=0` + `DIM_TYPE=1`，与 1600 档相同。

### 5.4 其他相关旧分支记录

- `b3-windowserver-fill-report.md` §3：Boot 5/Boot 7 对照中
  `PI active / bytesPerRow` 为 `2880×1800 / 11520`（Boot 7 与 Boot 5 均如此），
  说明 `getPixelInformation` 一直供出 11520；但该报告讨论的是 CG 模式行填充，
  并未提供 IOSurface 实际分配/翻转面的运行时读数。
- `b3-stage4-garble-report.md` §0/§4：曾以“实际面仍为原生 2560×1600/10240B”
  作为花屏几何假说之一，但当时明确标注“花屏 boot 的实际面几何无观测证据”；
  本轮也没有尚未更新的现场数值来关闭该假说。

## 6. 明确未知（不得在报告中冒充已证）

1. **实际翻转资源的 `flip+0x14` 行距（像素）在 1440 档的值**：
   无现场读数。旧分支仅在原生 1920×1080 面测过 1920；驱动当前也未发布该字段。
2. **WindowServer 是否为 2880×1800 重建独立 IOSurface、还是复用切换前面**：
   静态分配链表明创建参数支持 11520，但运行时“建面时机”仍未知。
3. **实际 `IOSurface` 对象的 pixel format、tiling 元数据与 VRAM 地址**：
   `ioreg` 不暴露 IOSurface 实例；IOAccelerator 的 `SurfaceList` 为空；
   无法从公共接口读出。
4. **1440 历史失败现场的表面地址**：`RBFBCap*` 未采集地址；当前 1440 禁用，
   无实时地址可对比。当前 1600 的 `RBFBHubpLast`/`Readback` 只能作为接口
   存在性的证明，不能外推到 1440。
5. **512B 行距 / 128px 宽度不对齐对 HUBP 线性扫描的影响**：
   没有找到 HUBP 要求 512B 或 128px 对齐的文档；旧分支 tiling A 级推导
   也说线性 tiling 写入字段与尺寸无关。目前只能记为“差异项”，不是根因。
6. **失败后的合成器冻结**：不在本轮范围，且如任务前提所述，在 1440 保持
   禁用时不需要解决。

## 7. 最小下一步只读探针（建议，不在本轮执行）

目标：用**一个极小、只读、opt-in** 的驱动侧探针，直接读取 WindowServer
实际提交给显示管线的表面参数，与驱动期望值对比；**不写任何寄存器**。

### 7.1 建议读数（全部只读）

在现有 `setAttribute('amtr')` 已通过 `ps` 指针验证并已取得
`_AMD_PIPE_FLIP *` 的位置（`RBAMDFramebuffer.cpp:2728` 附近）以及/或
`hubpPoll` 读取 `amtrFlipPtr` 的位置（`RBAMDFramebufferHUBP.cpp:814` 附近），
读取并发布：

| 键（建议） | 来源 | 说明 |
|---|---|---|
| `RBFBAmtrFlipPitch` | `*(u32 *)(flip + 0x14)` | **核心**：实际资源行距（像素）；解释见旧分支 `b3-flip-pitch-report.md` §3 |
| `RBFBAmtrFlipPitchSets` | 每次新事务读取计数 | 判定探针是否真被执行（规则：零读数≠无值） |
| `RBFBAmtrFlipAddrLo` / `Hi` | `flip + 0x08` / `+0x0c` | 实际提交的 surface 地址对；与 HUBP 实际地址对照 |
| `RBFBAmtrFlipFmt` | `flip + 0x00` | 资源格式码（原生曾见 6） |
| `RBFBAmtrFlipFmt2` / `Tile` | `flip + 0x18`（以及可选 `+0x30/+0x38/+0x3c`） | 格式/tiling 相关字段；按旧分支表标注为 B 级语义，仅作对照 |
| `RBFBCapBytesPerRow` | 当前 scaled slot 的 `scaled_w * 4` | 把驱动供出的 bytesPerRow 明确公布，避免只能在源码里算 |

同时可把 HUBP 实际读取的 primary address（低/高）加入 `RBFBCap*`，
但 **B3 不写地址**，所以它不是首要矛盾点。

### 7.2 触发/采集方式

1. 仅在 `-rbgpufb1440diag` 的既有诊断构建上增加上述只读发布；1440 仍默认禁用
   （`RBFBPreinstallTiers` 不带 1440；仅诊断 token 临时暴露）。
2. 需要用户单独批准下一次“重开 1440 诊断暴露 + 安装探针”的操作；
   安装后选择 1440，出现花屏时立即通过 SSH 采 `ioreg`，不等待画面恢复。
3. 判读：
   - `RBFBAmtrFlipPitch == 2880`：实际面行距与 11520 一致，**IOSurface 行距
     假设排除**，下一步转向转录/羽化/DMUB/MPC 等其它候选；
   - `RBFBAmtrFlipPitch == 1920` 或其他值：**表面未按 2880 重建/行距不一致**
     坐实，下一步讨论“在 setDisplayMode 切到 1440 前强制 WindowServer
     重建 surface 或让 B3 跟随实际 flip pitch”的受控方案；
   - `RBFBAmtrFlipPitchSets == 0`：说明探针未到达翻转链，不能据此判定。
4. 探针只读、无寄存器写；不修改当前已验证的 1600 档行为；采集完删除
   `-rbgpufb1440diag` 并重启，保持 1440 禁用。

### 7.3 若需要公开 API 侧补充（非必须）

- `getPixelInformation` 的返回值已知（源码 11520），但它只是驱动供值；
  可另加只读属性 `RBFBCapBytesPerRow` 让现场可直接读到，而不用依赖源码计算。
- 公共 `CGDisplayMode`/`IOSurface` API 无法取得上述实际行距/tiling/地址；
  因此不要把 `ioreg` 里 0 条 IOSurface 误读为“不存在面”，只能记为
  **该信息不经 IORegistry 发布**。

## 8. 安全约束与操作边界

- 1440×900 继续默认禁用；不把 2880×1800 加回 tier 表；不保留
  `-rbgpufb1440diag` 作为日常 boot-arg。
- 本轮未执行任何寄存器写、模式切换、安装、sudo、boot-args 修改；仅运行
  只读的 `ioreg`、`system_profiler`、`log show`、`./build/out/modeset` 列表。
- 后续若做探针：只做只读发布；不触碰 OTG/PHY/DP link/背光/电压；不改
  `DSCL_UPDATE`；不写 `DCSURF_*`；探针安装与 1440 暴露必须单独获批。
- 1440 失败后的合成器冻结是已知风险；探针实验仍以“切回 1600 后可能冻结、
  需重启”为前提，不把恢复路径当作安全保证。

## 9. 相关文件索引

- 当前分支源码：`src/fbkext/RBAMDFramebuffer.cpp:2144-2171`（getPixelInformation）、
  `src/fbkext/RBAMDFramebufferB3.cpp`（B3 写入与 capture）、
  `src/fbkext/RBAMDFramebufferHUBP.cpp:612-759`（hubpProgram，只写地址，
  不读 flip pitch）、`src/fbkext/RBAMDFramebufferVBL.cpp:230-290`（几何发布）、
  `src/common/rb_hubp.h`（pitch/addr 约束）。
- 当前分支现场报告：
  `docs/local/hidpi-b3-1440-diag-runtime-report.md`、
  `docs/local/hidpi-b3-1440-addr-config-result-report.md`、
  `docs/local/hidpi-b3-1440-failure-capture-analysis.md`。
- 旧分支静态证据：
  `/Users/monoku/Desktop/Radeonized copy/docs/local/b3-pool-format-report.md`（§2.5、§3.3、§7）、
  `.../b3-flip-pitch-report.md`（§3 `_AMD_PIPE_FLIP+0x14`、§5.1 只读发布设计）、
  `.../b3-hubp-tiling-report.md`（§3.5、§4）、
  `.../b3-windowserver-fill-report.md`（§3）、
  `.../b3-stage4-garble-report.md`（§0、§4）。
