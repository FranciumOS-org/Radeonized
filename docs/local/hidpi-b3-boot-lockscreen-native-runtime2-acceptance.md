# 总指挥验收报告 — 开机锁屏花屏收尾运行时分析

日期：2026-12-29
验收对象：`docs/local/hidpi-b3-boot-lockscreen-native-runtime2-report.md` 及提交 `e6bb12e`
基线：`wujie14-680m` @ `5c11c1e`
运行构建：UUID `8942657C-6EAB-3B5D-A7FA-9BAB940EF613`（`-rbgpufb3defer` 默认开启）

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 用户最新实机观测 | 采用用户原话“经肉眼观察，修复切换分辨率时的花屏问题后，开机不再花屏”，标注为目视、无逐帧/录屏 | 通过 |
| 数据衔接 | 引用 3bnd-iu 的开机序列（0x64 native → 0xc8 1440、FirstScaled FlipsBefore=113、FlipsDelta=0、FramesDelta=2）与 3bnd-jb 的 deferred 默认启动计数（Prepares=1/Commits=1）；未编造新读数 | 通过 |
| 判读合理性 | 将开机花屏与切换花屏同源归因（B3 几何写入先于首帧 1440 flip），以 deferred 写消除错配窗口解释目视消失；未声称逐帧验证或量化 | 通过 |
| 边界 | 保留 DMCUB 亮线候选未确认/未排除、1280 Bad=1 另有来源、睡眠/唤醒/无 flip/长时未覆盖 | 通过 |
| 改动范围 | 仅提交 `docs/JOURNAL.md`（`e6bb12e`）；未改源码/测试/硬件；未提交 docs/local 报告（由总指挥提交） | 通过 |
| 报告格式 | 符合模板，区分用户观测/文件读数/分析判读 | 通过 |

## 2. 验收结论

**通过（3bnd-jd 收尾分析）。** 结合用户最新目视确认与既有 3bnd-iu/3bnd-jb
数据，开机锁屏花屏在 `-rbgpufb3defer` 默认开启后不再出现，与切换花屏同源、
已由 deferred B3 写修复；本结论为用户目视级别，非逐帧验证。三项原始问题至此
均已收尾：切换花屏已修复并默认开启，关机回退确认由 WindowServer 主动请求
（非驱动自发），开机锁屏花屏已消失（目视）。剩余仅未覆盖项：睡眠/唤醒、
无 flip/pending、长时稳定性、逐帧/录屏证据。

**总指挥签名：Particle-1（总指挥） 2026-12-29**
