# VCN Phase 2l 验收报告（vcn-p2l）— 构建通过，实机待逐类验证

> 总指挥：Particle-1（总指挥）。分支 `wujie14-680m`。基线 `bd1339c`，提交 `1841bef`。
> 日期：2027-01-01。结论：**变体构建验收通过**；实机逐类测试待用户执行。

## 1. 验收对象

- 报告：`docs/local/vcn-p2l-shim-classes-report.md`（不提交）
- 提交：`1841bef`（`tools/vashim/Makefile`、`shim.c`、`vashim_test.c`）

## 2. 变体与核对

| class | 代表 id | patch imm |
|---|---|---|
| 5 | 0x731f | `b8 1f 73 00 00 90 90` |
| 6 | 0x7360 | `b8 60 73 00 00 90 90` |
| 7 | 0x7347 | `b8 47 73 00 00 90 90` |
| 8 | 0x73bf | `b8 bf 73 00 00 90 90` |
| 9 | 0x73df | `b8 df 73 00 00 90 90` |
| 10 | 0x73ff | `b8 ff 73 00 00 90 90` |

- 产物：`build/vashim/class{5..10}/AMDRadeonVADriver2.bundle`（+ 默认 class10）
- 构建验证（总指挥复核）：`class5..10` 六目录均存在；`make vashim-variants` / `vashim-test` 通过；
  本地 dlopen 读回 `patched=1` 且 imm 匹配；`/Library/GPUBundles/` 未动。

## 3. 用户实机步骤（逐类，建议顺序 8 → 9 → 5 → 7 → 6 → 10）

```sh
# 每轮：N = 8 / 9 / 5 / 7 / 6 / 10
sudo rm -rf /Library/GPUBundles/AMDRadeonVADriver2.bundle
sudo cp -R build/vashim/classN/AMDRadeonVADriver2.bundle /Library/GPUBundles/
defaults write com.apple.AppleGVA gvaForceAMDAVCDecode -bool true
defaults write com.apple.AppleGVA gvaForceAMDHEVCDecode -bool true
./build/out/vtdec
sleep 2
ioreg -rc RembrandtGPUPeer | grep -aoE '"vcnst_[a-z0-9_]+" ?= ?[0-9]+' | sort -u
/usr/bin/log show --last boot --info --debug --predicate 'process == "VTDecoderXPCService"' | tail -30
```

判读：`vashim: patched=1 ... class N` 确认变体生效；看 `Couldn't set the stream resolution`
是否消失、`vtdec` err 是否变化、`vcnst_verdict` 是否离开 1、status/power 是否离开全 1。
找到能通过的 class 后即可停止；每轮后如需切换先替换 bundle。

回滚（全部完成后）：
```sh
defaults delete com.apple.AppleGVA gvaForceAMDAVCDecode
defaults delete com.apple.AppleGVA gvaForceAMDHEVCDecode
sudo rm -rf /Library/GPUBundles/AMDRadeonVADriver2.bundle
```

## 4. 签名

签名：Particle-1（总指挥） 日期：2027-01-01（静态/构建部分）
