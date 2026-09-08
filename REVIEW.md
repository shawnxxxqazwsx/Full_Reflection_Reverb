# Full Reflection Reverb — 只读代码审查

**更正：** 本审查分支首版（`0094a37`）停在 `bf5ce19`，并误写「E1 未落地 / 只有 FOA」。**以本文为准：E1 已落地。**

审查对象：PR #1 分支 `cursor/full-reflection-reverb-plugin-774f`  
**HEAD：`063b989`**（2026-09-08）

范围（必须覆盖）：

| Commit | 内容 |
|--------|------|
| `e386d8d` | D3 / D1–D4 基线 |
| `6e3b5cc` | **E2** 天花 DSP（Barrel / Wide Barrel / Dome vault ISM + 轻度 FDN colour） |
| `bf5ce19` | **E3** vineyard / L-shape / polygon 折线墙 ER |
| `11d6990` | **E1** HOA2/HOA3 ACN/SN3D（ISM tap encode + FDN → `ambisonic(2/3)`；立体声/FOA/9.1.6/Auro 保持原路径） |
| `063b989` | **E1 测试** 放宽 HOA3 FDN 频带能量门槛以匹配 SN3D target |

审查链（E2→E3→E1）：**`6e3b5cc` → `bf5ce19` → `11d6990` → `063b989`**。

快照锁定 **`063b989`**。其后 `origin` 曾前进到 `3cc815a`（「Stop geometry rebuilds from wiping the FDN tank」）——那是 H1 后续修补，**不在本次范围**；下文 H1 仍按 `063b989` 表述。

本文件只记录问题与建议方向，**不改 DSP / UI**。

---

## 结论

**没有 Critical 问题。E1 HOA2/3 已在 `11d6990` / `063b989` 落地，不是「只有 FOA」。**

未发现崩溃、确定性炸音、surround 污染立体声 `process()`、或 D1 Side-only 回归。E2/E3 既有 High（FDN reset、凹槽回退等）**未被 E1 回归**。

`IsmSanityCheck` @ `063b989`：**全部通过**。D1 **corr=0.723**，D2 **mod corr=0.684**。

---

## E1 HOA2/3 — 独立分级（对照 `11d6990` / `063b989`）

### 状态

**已落地。** `ImmersiveLayout::hoa2` / `hoa3`；宿主选 `AudioChannelSet::ambisonic(2)`（9 ch）或 `ambisonic(3)`（16 ch）。无新 APVTS ID。无 4 阶、无双耳、无解码到扬声器。

### 立体声隔离（E1 专项）

`processBlock`（`063b989` `PluginProcessor.cpp`）仍是：

```
if (nOut > 2) { processSurround(...); return; }
// 立体声：ISM L/R + Mid/Side FDN
```

- HOA2（9）/ HOA3（16）走 `processSurround`，**不进入**立体声 `ism_.process` / `fdn_.process`。
- E1 diff **未改** `nOut==2` 循环、FDN Side 矩阵、modulation==0 整数 tap。
- FOA 后期仍 `fillFdnDecodeFoa`；HOA2/3 才 `fillFdnDecodeHoa`。
- 测试：`stereo process() still has early energy after HOA tables`；`FOA taps stay 4-channel after HOA encode`。
- **结论：E1 未打破立体声 / FOA / 9.1.6 / Auro 隔离。**

### E1 Critical

无。HOA3 与 9.1.6 同为 16 ch 时，`immersiveOf` **先**匹配 `create9point1point6*`；JUCE `getAmbisonicOrder()` 要求集合等于 `ambisonic(N)`，9.1.6 返回 −1。未见 HOA 矩阵写出 16 路以外、或立体声被 HOA 编码污染。

### E1 High

无 E1 独有的 Critical/High DSP 错误。

文档 High 见下方全局 **H6**：README 仍写「Ambisonic HOA | Not yet」——这是文档错误，不是代码未做。

### E1 Medium

- **输入只用 W。** `isAmbisonicBus(in)` 后仅 `ambisonicACN0=1`，Y/Z/X 与 2–3 阶丢弃。PR body 已写。插在完整 HOA 链上时罐送是全向。
- **`lateWidth` 不作用于 HOA decode**（与 9.1.6/Auro 相同；立体声 contract 未破）。
- **无 JUCE `AudioChannelSet` 级 HOA3≠9.1.6 测试。** 判别在 `immersiveOf`，`IsmSanityCheck` 只测 encode/decode 表。
- **`setSurroundDecode` / `hostMap_` 布局切换无锁**（全局 H2 的 surround 面；E1 写入 9×16 或 16×16 矩阵）。

### E1 Low

- `processSpeakers` 对每 tap 循环 `kMaxHoaChannels`（16）；9.1.6 VBAP 只用前 4 槽。
- `IsmTap.spkIndex/spkGain` 扩到 16，双银行复制更大（消息线程）。
- `063b989` 将 HOA3 三阶带能量门槛从偏紧改为 `e3 > 0.01`：target 0.07 → 7 路合计 ≈0.034，旧 0.05 会假红。**合理，不是掩盖静音。** 更好是逐 ACN 断言。

### E1 看起来正常

- `encodeHoaAcnSn3d`：ACN/SN3D（W=1，YZX，二阶 √3 与 (3z²−1)/2，三阶 √(5/8)/√(3/8)/√15）。order-1 **逐通道等于** `encodeFoaAcnSn3d`。平面波能量 ~2 / ~3 / ~4。
- 前→+X、左→+Y、上→+Z 且 ACN6。
- ACN0–15 **显式列出**（避开 JUCE enum 在 topSide 的空隙）。
- HOA3 FDN decode 点亮 16 路；HOA2 点亮 9 路；ISM taps 带 W 与 2/3 阶；fanHall+HOA3 仍编码。
- `FdnReverb` surround 上限 16 = HOA3，装满 `surroundW_`。
- 早场馈入罐仍是 `0.16 * W`（与 FOA 相同）。

---

## 全局 Critical

无。

---

## 全局 High（E2/E3/包装；E1 未回归这些）

### H1. 任意 geometry-dirty 都会 `reset()` 后期 FDN

- 文件：`Source/PluginProcessor.cpp` `rebuildEarly()`；`Source/FdnReverb.cpp` `applyRoomScale()`
- 现象：发布 ISM taps 后**总是** `fdn_.applyRoomScale()` → `applyDelayLengths()` + **`reset()`**。
- 为何要紧：`kGeometryIds` 含 `wallBeta*`、`airAbsorption`、`ismOrder`、`randomizeIsm`、`src/lis XYZ`、`planShape`、**`ceilingType`（E2）**。拖声源、改 β、切 Shape/Ceiling 会掐掉后期尾巴。E2/E3 让这类操作更频繁。
- 建议：只有 `roomMean` / 采样率变化才改线长并 reset；其余只 `publish` ISM + `setConfig()`（handoff / `ceilingColor`）。

### H2. FDN「握手」在音频已进入 `process()` 时仍改共享状态

- 文件：`Source/FdnReverb.cpp` `applyRoomScale()` / `process()` / `processSurround()`
- 现象：`audioGen_ == publishedGen_` 表示音频**已经开始**用当前代。消息线程看到相等就改 `length_[]` 并 `reset()`。空转 4000 次等不完一块。E1 的 HOA decode 矩阵同样无锁写入（`setSurroundDecode`）。
- 为何要紧：C++ data race。实听卡嗒 / 尾巴被抹；缓冲预分配，不太会崩。ISM 写另一 bank 相对安全。
- 建议：线长双缓冲，或块末发布 done 后再写；禁止音频跑着时 `reset()`。

### H3. E3：src/lis 在多边形外（仍在包围盒内）时静默回到鞋盒格点

- 文件：`Source/PlanGeometry.h` `collectPlanImages()`；`Source/ImageSourceEngine.cpp`（`reflected >= 3` 才 `usedPoly`）
- 复现：Studio Live `6×4`，L-Shape，src `(5.0, 1.0)`（包围盒内、L 凹槽外）→ `collect=0`，与同坐标鞋盒 **delay 逐 tap 相同**。
- 为何要紧：`clampPositionsToRoom` 只钳鞋盒 5 cm，不钳折线内部。选 L-Shape 再推进缺口，早期场变回鞋盒，无 UI / 无日志。
- 建议：失败勿静默回退；钳进多边形或保留上次折线 taps。测试应覆盖凹槽坐标。

### H4. `AudioProcessor::getName()` 仍返回「全反射混响」

- 文件：`Source/PluginProcessor.h:30`（`063b989` 未改）
- 为何要紧：GUI / APVTS 已英文；宿主插件列表常用 `getName()`。已知 mojibake 的最后一条可见中文。
- 建议：`getName()` 改 ASCII 产品名。

### H5. 默认构建仍是 `FRR_LISTENING_DEBUG_UI=ON`

- 文件：`CMakeLists.txt`；`scripts/macos-build.sh`；`Source/UiMode.h`
- 现象：Plan / Elevation / Per-wall β 源码仍编，默认隐藏。发版脚本打出旋钮调试 UI。
- 建议：`macos-build.sh` / 发版默认 `OFF`。

### H6. 仓库文档与 HEAD 脱节（PR body 已跟上，README/CHANGELOG 没有）

当前代码（`063b989`）：

- E2：`ceilingType` 进 ISM Z 格 + scatter + FDN `ceilingColor`，且在 `kGeometryIds`
- E3：Vineyard / L / Polygon 是折线墙镜像
- E1：`hoa2` / `hoa3`，`ambisonic(2/3)`，ACN/SN3D

仍过时：

- `README.md` 中英 Size / 试听 / Host IDs：Vineyard bbox、天花只绘制、**「Ambisonic HOA | Not yet」**
- `CHANGELOG.md` 1.2.0：Vineyard bbox、Ceiling drawing-only
- PR #1 body **已**写 E2/E3/E1（以 body 为准时不要只读 README）

---

## Medium

### M1. E3 L 形是凹室，可见性 DFS 不是完整凹室 ISM

- 文件：`Source/PlanGeometry.h` `collectDfs` / `visiblePath` / `buildPlanLoop`
- 测试：L vs 鞋盒 ΔmeanDelay **0.288 ms**、ΔmeanDir **0.025**、tap 数 24=24。Studio 尺寸上几乎听不出。
- 建议：文档写明凹室近似；或缺口遮挡。

### M2. 折线墙 `faceFromOutward` 把内角墙映射到 L/R/F/B

- 文件：`Source/PlanGeometry.h` `addWall()` / `faceFromOutward()`
- 为何要紧：C2 每墙 β 在 L / vineyard 上语义漂移。

### M3. Listening-debug UI 双份 APVTS attachment

- 文件：`PluginEditor.cpp`（debug `shapeAt_` / `ceilAt_`）；隐藏 `RoomPlanPanel` 仍绑定同一 ID。`srcZ`/`lisZ` 同时 Knob + Meter。
- `OFF` 恢复路径较好；**ON 时双绑定**。

### M4. Debug Size 菜单不随参数回写；Ceiling tooltip 冻在 Flat

- 文件：`PluginEditor.cpp` `setupSizeMenu()`

### M5. `lateWidth` 只作用于立体声 FDN decode

- 文件：`FdnReverb.cpp` `process()` vs `processSurround()`
- E1 之后 HOA2/HOA3 同样忽略 Late Width。

### M6. `setStateInformation` 不显式 dirty 几何

- 文件：`PluginProcessor.cpp` — 只 `replaceState`。E2/E3/E1 后 shape / ceiling / immersive taps 更依赖这次重建。

### M7. Immersive host-map 回退可能撞车；无 JUCE 级映射测试

- `fillHostMap()`：`Lss` 与 `Lsr` 都可回退到 `leftSurround`
- 标准 JUCE ITU 集合上不撞（`2bd6c1b` 仍在）
- E1：`fillHoaHostMap` 缺类型时回退为序号 `i`；测试只跑 encode/decode 表，**没有** `AudioChannelSet` 实例

### M8. E2 把整段 Z 格周期改成 `ceilingEffectiveLz`

- 一阶地面仍与 `lz` 无关；`|n|≥1` 的地面/混合像也按加高周期走。
- 测试：flat mean 15.187 ms vs dome 15.339 ms，Edome ≈ 0.90× Eflat。

### M9. 切 Ceiling 走 geometry 路径 → 再触发 H1

- `ceilingType` 在 `kGeometryIds` 不在 `kLateIds`。本可只更新 taps + `setConfig(ceilingColor)`。
- D4 耦合合理：`ceilExtra` 随用户 HF 与 `extra` 衰减；**不**提高 `airAbsorption`。

### M10. 测试缺口（E2/E3/E1 之后变大）

- Fan/Wrap 冒烟仍常按默认鞋盒+Flat 建 taps（未设预设的 `planShape` / `ceilingType`）。
- 无 L 凹槽回退（H3）。
- 无 `lateWidth` / D4 大厅 HF 的定量断言。
- 无 processor 级 `nOut==2` vs `nOut>2`（无 JUCE）。
- 无 HOA3 vs `create9point1point6()` 的 **JUCE `AudioChannelSet` 判别**测试（逻辑在 `immersiveOf` 里，测试覆盖不到）。
- 无 CI。Linux 默认 `c++`→clang 缺 `-lstdc++` 软链。

### M11. HOA 输入仍只用 W（Y/Z/X 与 2–3 阶被丢）

- 文件：`PluginProcessor.cpp` `applyImmersiveRouting()` — `isAmbisonicBus(in)` 后只给 `ambisonicACN0` 权重 1。
- PR body 已写明。插在完整 HOA 链上时，罐送是全向，不是输入的方向/高阶。不是回归，但是听感陷阱。

---

## Low

### L1. `applyLateConfig()` 用 `fade0 + 9 ms` 反推 tMix

- D3 fade 已是 18–28 ms。大厅最多偏约 5 ms；`sizeEase` 实际误差很小。

### L2. 折线 ISM 消息线程最坏情况偏重

- 椭圆 16 墙 × order 5 DFS；不在音频线程。

### L3. Surround / HOA 早期只用左耳 Lagrange

- `processSpeakers()` 丢 ITD。

### L4. 包装 / 工程卫生

- `macos-build.sh` 只打印 ad-hoc `codesign`。
- 未用 `juce_recommended_warning_flags`。
- 本环境不能打 AU / 通用二进制 / `auval`。
- VST3 官方 Ambisonics 上限 3 阶（25 ch HOA4 本来就不该走 VST3）——与「无 4th-order」一致。

### L5. `kPlanPreviewTooltip` 仍写 bbox ER

- E3 后只应作未知 shape 的 fallback。

### L6. E1：`processSpeakers` 对所有 immersive tap 循环 16 个 HOA 槽

- 9.1.6 / Auro VBAP 只用前 4 个，其余为 0。多做空乘。`IsmTap` 每 tap 多 12 个 float，双银行复制更大（仍在消息线程）。

### L7. `063b989` 放宽 HOA3 FDN 频带能量门槛

- 3 阶目标 0.07 → 单通道能量 0.0049；7 路合计 ≈ 0.034，旧门槛 0.05 会假红。改为 `e3 > 0.01` **数学上合理**，不是掩盖静音。仍建议断言「每路 ACN 都 > ε」而不是整带求和。

---

## E2（`6e3b5cc`）

| 声称 | 核查 |
|------|------|
| Flat 保持精确 Z 格 | `ceilingEffectiveLz(flat)==lz`，`scatter==1`，`fdnColor==0`；Habets / 一阶时间测试未动 |
| Barrel / Wide Barrel / Dome 提高天花像周期 + 每天花命中 scatter | `lzUse` + `ceilScat^hitsZH`；不改 `wallBetaCeil` 参数本身 |
| 不提高 `airAbsorption` | `airPoleFromDistance` 无拱形项 |
| 轻度 FDN 颜色，用户 HF / D4 extra 已暗则退 | `updateGains()` `ceilExtra` |
| 立体声 `process()` 不变 | E2 diff 不含该函数 |

缺口：见 H1（切 Ceiling 会 reset FDN）、M8（整段 Z 周期）。

---

## E3（`bf5ce19`）

| 声称 | 核查 |
|------|------|
| Vineyard / L / Polygon 离开 bbox | `usesPolygonalIsm` 含三者；测试 vs 鞋盒可区分 |
| Fan / Ellipse / Horseshoe 仍 C1 | 未改其折线；仍 vs scale warp |
| 鞋盒 / corridor 精确 | corridor same-delay 通过 |
| 工厂 Fan/Wrap 坐标在多边形内 | Symphony Wrap / Fan Intimate / Ellipse Court：内部 |
| 立体声不变 | 只改 `PlanGeometry` / 测试 / tooltip |

缺口：见 H3、M1、M2。L 在 Studio 尺寸上差异很小。

---

## E1 HOA（`11d6990` / `063b989`）

| 声称 | 核查 |
|------|------|
| HOA2 = 9 ch `ambisonic(2)`，HOA3 = 16 ch `ambisonic(3)` | `hoa2`/`hoa3`；`isBusesLayoutSupported` 走 `isAmbisonicBus` |
| ACN / SN3D | `encodeHoaAcnSn3d`：W=1，YZX，二阶 √3 / (3z²−1)/2，三阶 √(5/8) √(3/8) √15 — 与 Ambix SN3D 一致。平面波能量 ~2 / ~3 / ~4 |
| FOA 路径不变 | 后期仍 `fillFdnDecodeFoa`；早期改走 `encodeHoaAcnSn3d(1)`，测试与 `encodeFoaAcnSn3d` 逐通道相等；FOA tap 的 ACN4–15 保持 0 |
| HOA in 只用 W | `isAmbisonicBus` + `ambisonicACN0`（M11） |
| 只用公开 `AudioChannelSet` API | `ambisonic(2/3)`；ACN0–15 **显式列表**（避开 JUCE enum 在 topSide 处的空隙） |
| HOA3 与 9.1.6 区分（同为 16 ch） | `immersiveOf`：**先** ITU/Atmos `create9point1point6*`，再 `isHoa3`。JUCE `getAmbisonicOrder()` 要求集合 **等于** `ambisonic(N)`，9.1.6 返回 −1 |
| 无 4 阶 / 无双耳 / 无解码到扬声器 | 代码无 `ambisonic(4)`、无 binaural |
| 立体声 / FOA / 9.1.6 / Auro / Late Width / Modulation 不变 | E1 未改立体声 `process()`、未改 FDN Side 矩阵 / modulation-off 整数路径；`lateWidth` 仍仅立体声（M5，原已如此） |

`FdnReverb::setSurroundDecode` 上限 16 = HOA3，正好装满 `surroundW_[16*16]`。

---

## D1–D4 与回归（基线 `e386d8d`，HEAD `063b989`）

| 项 | 声称 | HEAD 核查 | 回归？ |
|----|------|-----------|--------|
| D1 立体声宽度 | mean-zero Side，Pearson ~0.723，Mid>2×Side | **corr=0.723**，mid=6.51e-2，side=1.05e-2 | 否 |
| D1 `lateWidth` | 立体声 decode 后乘 Side | 立体声有；surround/HOA 无（M5） | 立体声未破 |
| D2 Modulation | 0 = 整数 tap；0.22 = LFO | **mod corr=0.684** | 否 |
| D3 Handoff | 18–28 ms fade；sizeEase 仅 tMix>55 ms | `buildTaps` 未改；默认 fade0=41.0 ms | 否 |
| D4 Air/HF | 大厅 FDN 多一点 HF；ISM air 只跟距离 | `extra` 仍在；E2 只在非 Flat 叠加 `ceilExtra` | 否（Flat）；Dome 有意略暗 |
| 立体声隔离 | `nOut>2` → surround | HOA2(9)/HOA3(16) 走 surround；`nOut==2` 仍是 ISM L/R + Mid/Side FDN | 否 |
| ITU 9.1.6 | 独立 bed + host-map | 角度表仍在；先于 HOA3 匹配 | 代码仍在 |
| 中文 UI | 编辑器英文 | 仅 `getName()` 含 CJK（H4） | GUI OK |
| Side-only 后期 | 已修 | Mid≫Side | 仍修好 |

E2/E3/E1 **都没有**改立体声 `process()` 循环、FDN Side 矩阵、或 modulation==0 的整数读指针。

---

## FRR_LISTENING_DEBUG_UI

| 检查 | 结果 |
|------|------|
| Plan 隐藏、源码仍编译 | 是 |
| 参数 ID 稳定 | 是（E1 无新 APVTS ID；HOA 靠宿主总线） |
| `OFF` 恢复 v7e | 是 |
| Debug 下 Per-wall β | 不可见 |
| 双 attachment | 是（M3） |
| HOA 额外 UI | 无（声称如此；宿主选 `ambisonic(2/3)`） |

---

## 看起来正常（已核对）

- 立体声：mono 和、ISM L/R、0.16 早场馈入、等功率 dry/wet；`nOut>2` 早退。
- `processBlock` 无堆分配；ISM/FDN 预分配；块 >4096 切片。
- ISM 双缓冲写非活动 bank。
- Habets 1/(4πr) 与逐墙 β：relerr 0。
- `airAbsorption==0` 旁路极点；Randomize 抖动镜像位置。
- LFE 不进 VBAP；FOA 前→+X、左→+Y、上→+Z。
- Auro 14 ch 用公共 `channelSetWithChannels`。
- Size / Fan-Wrap 仍写那 11 个 float ID；面会 trim 回 0.98。
- 默认 6×4×3 非立方。
- E2 Flat 不改 Habets；Dome ER 更晚/更弱。
- E3 工厂坐标在多边形内；corridor 与鞋盒 delay 相同。
- E1：order-1 encode ≡ FOA；HOA3 平面波能量 ~4；FOA tap 高阶槽为 0；fanHall+HOA3 仍编码；ACN 类型显式列出；`immersiveOf` 先 9.1.6 后 HOA3。
- JUCE `getAmbisonicOrder()` 对非精确 ambisonic 集合返回 −1（9.1.6 不会仅因 16 ch 变成 HOA3）。

---

## 测试

本环境（Linux，`g++`，`FULLREFLECTION_BUILD_PLUGIN=OFF`），源树 `063b989`：

```
IsmSanityCheck → All sanity checks passed.
FDN late M/S  corr=0.723
FDN mod M/S   corr=0.684
```

**未能运行：** JUCE 插件 / VST3 / AU / `auval` / 通用二进制 / 宿主内 9.1.6·Auro·FOA·HOA 听感 / debug UI 开关的 GUI。E3 凹槽回退用独立探针确认，不在仓库测试里。

---

## Merge / Mac 打包清单

1. 定 Listening-debug UI 是否发版默认（H5）。
2. 同步 README / CHANGELOG 与 E2+E3+E1（H6）。PR body 已较新。
3. `getName()` ASCII（H4），再 `auval -v aufx FrRv FlRf`。
4. 发版至少 ad-hoc `codesign`。HOA3 需宿主真正实例化 `ambisonic(3)`（Reaper / Nuendo / Ardour）；Live / GarageBand / 本仓库 Standalone 仍是立体声。
5. Linux CI 不要假设系统 `c++`（clang）能链 `libstdc++`。
6. VST3 Ambisonics 停在 3 阶是格式上限，不是漏做。

---

## 建议修复顺序（不在本审查里做）

1. H1/H2 — 几何更新不要 reset FDN；修好握手  
2. H3 — E3 凹槽回退 + 测试  
3. H4/H5/H6 — 名称、默认 UI、文档（含 README 的「HOA Not yet」）  
4. M3/M4 — debug UI attachment / Size 同步  
5. M6 — session 加载后强制 rebuild  
6. M10 — Fan/Wrap 用真实 shape/ceiling；JUCE 级 HOA3≠9.1.6；补 D4 / host-map  
