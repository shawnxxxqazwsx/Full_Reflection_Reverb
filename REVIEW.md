# Full Reflection Reverb — 只读代码审查

审查对象：PR #1 分支 `cursor/full-reflection-reverb-plugin-774f`  
HEAD：`bf5ce19`（2026-09-08）  
范围：`e386d8d`（D3）→ `6e3b5cc`（E2 天花 DSP）→ `bf5ce19`（E3 vineyard / L / polygon ER）  
未实现：E1 HOA（树内只有 FOA `ambisonic(1)`）。

本文件只记录问题与建议方向，**不改 DSP / UI**。

---

## 结论

**没有 Critical（崩溃、确定性炸音、立体声 `process()` 被 surround 污染、D1 Side-only 回归）问题。**

D1–D4 在当前 HEAD 上仍然成立；`nOut > 2` 才进 `processSurround`，立体声路径在 E2/E3 中未被改写。  
真正会咬试听 / merge / Mac 打包的是：**几何脏参数会 reset 整个 FDN**、**E3 在凹槽外静默回退鞋盒格点**、**`getName()` 仍是中文**、**默认仍编 Listening-debug UI**、以及 **README/CHANGELOG/PR 正文与 HEAD 不符**。

---

## Critical

无。

---

## High

### H1. 任意 geometry-dirty 都会 `reset()` 后期 FDN

- 文件：`Source/PluginProcessor.cpp` `rebuildEarly()`；`Source/FdnReverb.cpp` `applyRoomScale()`
- 现象：`rebuildEarly()` 在发布 ISM taps 后**总是**调用 `fdn_.applyRoomScale()`，而后者在握手后执行 `applyDelayLengths()` + **`reset()`**（清零 16 条延迟线）。
- 为何要紧：`kGeometryIds` 包含 `wallBeta*`、`airAbsorption`、`ismOrder`、`randomizeIsm`、`src/lis XYZ`、`planShape`、**`ceilingType`（E2）**。拖 Source、改 Wall β、切 Shape/Ceiling，后期尾巴会被瞬间掐掉再重建。E2/E3 让这类操作更频繁。
- 建议：只有 `roomMean` / 采样率变化才改线长并 reset；β / 坐标 / Shape / Ceiling 只 `publish` ISM，FDN 用 `setConfig()` 更新 `handoffGain` / `ceilingColor`。

### H2. FDN「握手」在音频线程已进入 `process()` 时仍会改共享状态

- 文件：`Source/FdnReverb.cpp` `applyRoomScale()` / `process()` / `processSurround()`
- 现象：`audioGen_ == publishedGen_` 表示音频线程**已经开始**用当前代，不是「这一块已经结束」。消息线程看到相等就立刻改 `length_[]`、`write_[]`、并 `reset()` 缓冲。空转上限 4000 次，远不够等完一个 `processBlock`。
- 为何要紧：C++ data race（UB）。实听上是卡嗒 / 尾巴被抹掉，预分配所以不太会崩。ISM 双缓冲写的是另一 bank，相对安全；FDN 没有双缓冲。
- 建议：延迟线长度用双缓冲，或等 `audioGen_` 在块末尾发布「done」后再写；禁止在音频跑着时 `reset()`。

### H3. E3：src/lis 在多边形外（仍在包围盒内）时静默回到鞋盒格点

- 文件：`Source/PlanGeometry.h` `collectPlanImages()`（`listenerInsideShape` 失败则 `return 0`）；`Source/ImageSourceEngine.cpp` `reflected >= 3` 才 `usedPoly`，否则走 Allen–Berkley 格点。
- 复现（本环境探针，同一 src）：Studio Live `6×4`，L-Shape，src 放在凹槽 `(5.0, 1.0)`（包围盒内、L 外）  
  - `collectPlanImages` = **0**  
  - `buildTaps` 与同坐标鞋盒 **delay 逐 tap 相同**
- 为何要紧：调试 UI 的 Src XY 只钳在鞋盒 5 cm 内（`clampPositionsToRoom`），**不钳到折线内部**。用户选 L-Shape 再把声源推进缺口，早期场突然变回鞋盒，无 UI / 无日志。Vineyard / Polygon 贴边时同样会发生。
- 建议：失败时不要静默回退；钳 src/lis 进多边形，或保留上次折线 taps 并标「outside plan」。测试应覆盖凹槽坐标。

### H4. `AudioProcessor::getName()` 仍返回「全反射混响」

- 文件：`Source/PluginProcessor.h:30`
- 现象：GUI / APVTS 名称已英文化（1.0.2 / 1.0.3），但宿主插件列表常用 `getName()`。`PRODUCT_NAME` 是 `"Full Reflection Reverb"`。
- 为何要紧：这是已知中文 mojibake 的最后一条宿主可见字符串。Logic / AU 校验显示名可能再次乱码。
- 建议：`getName()` 改回 ASCII 产品名；中文只留在 README。

### H5. 默认构建仍是 `FRR_LISTENING_DEBUG_UI=ON`

- 文件：`CMakeLists.txt`（option 默认 ON）；`scripts/macos-build.sh` 未传 `OFF`；`Source/UiMode.h`
- 现象：Plan / Elevation / Per-wall β **源码仍编译**，但默认隐藏。`macos-build.sh` 打出来的 VST3/AU 是旋钮调试 UI。
- 为何要紧：merge 到 main 会把临时 UI 当正式编辑器。C2 的每墙 β 在调试 UI 里不可见（只在隐藏的 `RoomPlanPanel` 上），听感与文档「ROOM PLAN → Per-wall β」对不上。
- 建议：发版 / `macos-build.sh` 默认 `OFF`；或把 debug flag 改成默认 OFF，试听时再开。

### H6. 文档 / PR 正文与 HEAD 脱节（会误导试听与 merge）

当前代码：

- E2：`ceilingType` **已进 ISM Z 格 + scatter + FDN `ceilingColor`**，且在 `kGeometryIds`
- E3：Vineyard / L / Polygon **已是折线墙镜像**，不再是 bbox

仍写「天花只绘制 / Vineyard 仍是包围盒」的位置：

- `README.md`（中英 Size / 试听 / Host IDs）
- `CHANGELOG.md` 1.2.0 Geometry / Ceiling 条
- PR #1 body（停在 `e386d8d` 的 D1–D4，未提 E2/E3）

试听清单还写「Vineyard / L-Shape 不应改变早期」——按 HEAD 这是错的。

---

## Medium

### M1. E3 L 形是凹室，可见性 DFS 不是完整凹室 ISM

- 文件：`Source/PlanGeometry.h` `collectDfs` / `visiblePath` / `buildPlanLoop`（L 为 6 段折线）
- 现象：序列反射只检查「是否打到预定墙段」，不保证折线段之间的路径不穿出 L 的缺口。
- 为何要紧：Fan / Ellipse 近似凸；L 明确凹。高阶 tap 可能是几何上不存在的路径。测试里 L vs 鞋盒只差 ΔmeanDelay **0.288 ms**、ΔmeanDir **0.025**、tap 数 24=24，Studio Live 尺寸上几乎听不出。
- 建议：文档写明「凹室近似」；考虑缺口遮挡，或 L 只用一阶 + 鞋盒高阶。

### M2. 折线墙的 `faceFromOutward` 把内角墙映射到 L/R/F/B

- 文件：`Source/PlanGeometry.h` `addWall()` / `faceFromOutward()`
- 现象：L 缺口边会被标成 Right / Front，与外墙共用 `wallBetaR` / `wallBetaF`。
- 为何要紧：C2 每墙 β 在 E3 形状上语义漂移；拉「Right β」也会打到 L 的内角。
- 建议：内角用独立 trim，或 tooltip 写明「折线墙只按法向归到四面」。

### M3. Listening-debug UI 双份 APVTS attachment

- 文件：`Source/PluginEditor.cpp`（debug 下 `shapeAt_` / `ceilAt_`）；`Source/RoomPlanPanel.cpp`（隐藏面板仍创建同一 ID 的 ComboBoxAttachment + 六面 β SliderAttachment）；`srcZ`/`lisZ` 同时有 Knob + Meter attachment。
- 为何要紧：JUCE 对同一参数两个 ComboBoxAttachment 会抢 `onChange`。`FRR_LISTENING_DEBUG_UI=OFF` 时编辑器不再挂 shape/ceil，恢复路径较好；**ON 时是双绑定**。
- 建议：隐藏 Plan 时不要构造 attachment（或改用普通 listener）；srcZ 只保留一份。

### M4. Debug Size 菜单不随参数回写；Ceiling tooltip 冻在 Flat

- 文件：`PluginEditor.cpp` `setupSizeMenu()` — `sizeBox_` 无 `syncSizeBoxFromParams`；`ceilBox_.setTooltip(ceilingHonestyTooltip(flat))` 只设一次。隐藏的 `RoomPlanPanel` 才有同步。
- 建议：把 Panel 的 sync / tooltip 提到编辑器，或 debug 下复用 Panel 的 combo 而不是再做一套。

### M5. `lateWidth` 只作用于立体声 FDN decode

- 文件：`Source/FdnReverb.cpp` `process()` Mid/Side 缩放；`processSurround()` 不用 `lateWidth`
- 为何要紧：9.1.6 / Auro / FOA 下 Late Width 旋钮无声。立体声 contract 仍成立，但是 UI/DSP 不同步。
- 建议：surround 忽略则 disable 旋钮；或对 bed 做类似的宽度缩放。

### M6. `setStateInformation` 不显式 dirty 几何

- 文件：`Source/PluginProcessor.cpp` `setStateInformation()` → 只 `replaceState`
- 为何要紧：依赖 APVTS listener。JUCE 版本若对未变化参数不回调，session 加载后仍用旧 taps。E2/E3 后 shape/ceiling 更依赖这次重建。
- 建议：`replaceState` 之后强制 `geometryDirty_` / `lateDirty_`，若已 `prepare` 则 `rebuildEarly()`。

### M7. Immersive host-map 回退可能撞车；无 JUCE 级映射测试

- 文件：`PluginProcessor.cpp` `fillHostMap()`：`Lss` 与 `Lsr` 都可以回退到 `leftSurround`
- 现象：JUCE `create9point1point6ITU()` 同时有 `leftSurroundSide` + `leftSurround` 时不撞（Lss 命中 Side，Lsr 回退 Surround）——这是 `2bd6c1b` 对「ITU 环绕静音」的修复，逻辑仍在。
- 缺口：测试只断言 `SpeakerLayout` 角度，**没有**用 `AudioChannelSet` 跑 `fillHostMap`。自定义 16 ch / 无类型总线仍可能双写同一 host ch。
- `isAuro131()` 对「14 ch + LFE + TFC + topMiddle + 无 Tsl」偏松。

### M8. E2 把整段 Z 格周期改成 `ceilingEffectiveLz`，不只「天花镜像」

- 文件：`ImageSourceEngine.cpp`：`iz = (1-2r)*src.z + 2n*lzUse`（鞋盒格点与折线+Z 都如此）；`ceilScat` 只乘 `hitsZH`
- 现象：一阶地面（n=0,r=1）仍与 `lz` 无关；但 `|n|≥1` 的地面/混合像也按加高后的周期走。
- 为何要紧：Barrel/Dome 会轻微改地面到达时间。测试：flat mean 15.187 ms vs dome 15.339 ms，Edome ≈ 0.90× Eflat。
- 建议：只拉伸天花板像，或文档改成「Z 格周期 = 平均拱高」。

### M9. E2 切 Ceiling 走 geometry 路径 → 再次触发 H1 的 FDN reset

- `ceilingType` 在 `kGeometryIds` 不在 `kLateIds`。改拱形本可只更新 ISM taps + `setConfig(ceilingColor)`，现在会整罐 reset。
- D4 耦合本身合理：`ceilExtra *= (1-0.70*hf) * (1-0.55*extra/0.26)`，且**不**提高 `airAbsorption`。

### M10. 测试缺口（E2/E3 之后变大）

`IsmSanityCheck` 在 `bf5ce19` **全部通过**，但：

- Fan/Wrap 冒烟**没有**把 `pc.planShape` / `ceilingType` 设成预设值，仍按默认鞋盒+Flat 建 taps。
- 无 L 凹槽回退测试（H3）。
- 无 `lateWidth` 数值断言、无 D4「大厅 HF 更暗」的频谱/pole 断言。
- 无 processor 级 `nOut==2` vs `nOut>2` 测试（无 JUCE）。
- 无 CI（`.github/` 空）。Linux 默认 `c++`→clang 且缺 `libstdc++.so` 软链，CMake 用系统 `c++` 会失败；本次用 `g++` 才编过。

---

## Low

### L1. `applyLateConfig()` 用 `fade0 + 9 ms` 反推 tMix

- 文件：`PluginProcessor.cpp`；`ImageSourceEngine.cpp` 里 fade 已是 18–28 ms（D3）
- Studio（18 ms）正确；大厅最多偏约 5 ms。`sizeEase` 要 t>62 ms 才 >1，实际增益误差很小。注释仍写「fade is 18 ms」。
- `handoffGainFromEdr` 的测试也把 `lateHandoffSeconds`（实为 fade0）当成 tMix。

### L2. 折线 ISM 消息线程最坏情况偏重

- `kMaxPlanImages=768`，椭圆 16 墙 × order 5 DFS，超过 cap 后仍可能先走一段。不在音频线程，但拖 Shape 可能卡 UI。

### L3. FOA / surround 早期只用左耳 Lagrange（`delayIntL`）

- `processSpeakers()` 丢掉 ITD。与「VBAP / FOA 方向」一致，但和立体声耳间距合同不一致。

### L4. 包装 / 工程卫生

- `macos-build.sh` 只打印 ad-hoc `codesign`，不签、不公证。Gatekeeper 会隔离。
- `HARDENED_RUNTIME_ENABLED ${APPLE}` 在非 Apple 上展开为空，问题不大。
- 未用 `juce_recommended_warning_flags`。
- `AU_SANDBOX_SAFE TRUE` + `COPY_PLUGIN_AFTER_BUILD` 在 Apple 上合理；Linux 云环境**不能**打 AU / 通用二进制 / `auval`。

### L5. `kPlanPreviewTooltip` 仍写「early reflections still use shoe-box (bbox)」

- E3 后只应作为未知 shape 的 fallback。

---

## D1–D4 与回归（对照 PR 正文，HEAD = bf5ce19）

| 项 | 声称 | HEAD 核查 | 回归？ |
|----|------|-----------|--------|
| D1 立体声宽度 | mean-zero Side + Walsh bit3，Side 0.130，Pearson ~0.723，Mid>2×Side | `FdnReverb::prepare()` 仍减去 side 均值并 RMS 归一化。`IsmSanityCheck`：**corr=0.723**，mid=6.51e-2 > 2× side=1.05e-2 | 否 |
| D1 `lateWidth` | 默认 1.0，decode 后乘 Side | 立体声 `process()` 有；surround 无（M5） | 立体声未破 |
| D2 Modulation | 0 = 整数 tap；0.22 = LFO+Lagrange+邻线 bleed | `modulate` 开关仍在；mod corr=**0.684** | 否 |
| D3 Handoff | Studio fade 18 ms；大厅最长 28 ms；sizeEase 仅 tMix>55 ms | `buildTaps` 仍如此；默认 fade0 打印为 41.0 ms（=50−9）。E2/E3 未改这段 | 否 |
| D4 Air/HF | 大厅 FDN 多一点 HF；用户 HF 已暗则退；ISM air 仍只跟距离 | `updateGains()` 的 `extra` 仍在；E2 只**叠加** `ceilExtra`，Flat 时为 0。`airPoleFromDistance` 无 `roomMean` | 否（Flat）；Dome 会再加点 FDN HF（有意） |
| 立体声隔离 | `nOut>2` → surround | `processBlock` 未改；E2/E3 diff 不含此函数 | 否 |
| ITU 9.1.6 | 独立 bed + host-map 回退 | `makeItu916()` ±15°/±110° 仍在；测试过角度 | 代码仍在；缺 JUCE host-map 测试 |
| 中文 UI | 编辑器英文 | `Source/` 仅 `getName()` 含 CJK（H4） | GUI OK |
| Side-only 后期 | 已修 | Mid≫Side，corr=0.723 ≠ −1 | 仍修好 |

E2/E3 **没有**改 `process()` / `processSurround()` / FDN Side 矩阵 / modulation-off 整数路径。

---

## E2 / E3 专项

### E2（`6e3b5cc`）看起来成立的部分

- Flat：`ceilingEffectiveLz == lz`，`ceilingScatter == 1`，`ceilingFdnColor == 0` → 鞋盒 Habets / 一阶时间测试未动。
- Dome/Barrel 提高有效 Lz + 天花命中额外损耗；FDN 颜色随用户 HF 与 D4 `extra` 衰减。
- `airAbsorption` 未被拱形加大。
- 调试 UI 有 Ceiling combo，ID 仍是 `ceilingType`。
- 测试：vault 仍能建 taps；dome 更晚/更弱；dome 下立体声 `process()` 仍有能量。

### E3（`bf5ce19`）看起来成立的部分

- `usesPolygonalIsm` 含 vineyard / lShape / polygon；鞋盒 / corridor 仍走精确格点（corridor same-delay 测试过）。
- 工厂 Fan/Wrap 坐标（Symphony Wrap、Fan Intimate、Ellipse Court）在对应多边形**内部**。
- Studio Live 默认 XYZ 在 vineyard / polygon / L 内（未进缺口时 E3 会生效）。
- 测试：三形状 vs 鞋盒可区分；`collectPlanImages` 一阶墙 ≥2。
- Tooltip 已改成「wrapping / L polyline / 8-segment」，不再说 bbox。
- 未引入 HOA。

### E3 主要风险

见 **H3**（凹槽静默回退）与 **M1/M2**（凹室 + 墙面归类）。

---

## FRR_LISTENING_DEBUG_UI

| 检查 | 结果 |
|------|------|
| Plan 隐藏、源码仍进 `target_sources` | 是（`PluginEditor` 始终构造 `RoomPlanPanel`） |
| 参数 ID 未改名 | 是（`Parameters.h` 无重命名） |
| `OFF` 恢复 v7e | 是：debug combo 隐藏，Plan 显示；W/D 与 Src/Lis 旋钮隐藏，改由 Plan 拖动 |
| Debug 下 Per-wall β | **不可见**（只在隐藏 Panel 里） |
| Debug 下双 attachment | 是（M3） |
| Size 菜单 | 只写、不读（M4） |

---

## 看起来正常的部分（已核对）

- 立体声 `process()`：mono 和、ISM L/R、0.16 早场馈入 FDN、等功率 dry/wet；`nOut>2` 早退。
- `processBlock` 无堆分配；ISM/FDN 缓冲预分配；块 >4096 会切片。
- ISM 双缓冲 + 代数握手写**非活动** bank。
- Habets 1/(4πr) 与逐墙 β 乘积（测试 relerr 0）。
- `airAbsorption==0` 旁路一阶极点。
- Randomize ISM 对镜像位置做确定性抖动。
- ITU 与 Atmos 角度表分离；LFE 不进 VBAP。
- FOA ACN/SN3D：前→+X，左→+Y，上→+Z；输入只用 W。
- Auro 14 ch 用公共 `channelSetWithChannels`（无 private initializer_list）。
- Size / Fan-Wrap 仍只写那 11 个 float ID，另设 choice；面会 trim 回到 0.98。
- 默认房间 6×4×3 非立方；工厂表非立方。
- `IsmSanityCheck` @ `bf5ce19`：**全部通过**（见下）。

---

## 测试

本环境（Linux，`CMAKE_CXX_COMPILER=g++`，`FULLREFLECTION_BUILD_PLUGIN=OFF`）：

```
/tmp/frr-tests/IsmSanityCheck
→ All sanity checks passed.
FDN late M/S  corr=0.723   (PR 声称 0.723)
FDN mod M/S   corr=0.684   (PR 声称 0.684)
```

**未能运行：**

- JUCE 插件 / Standalone / VST3（未 FetchContent；系统 `c++`→clang 缺 `-lstdc++`）
- AU、`auval`、通用二进制、codesign（非 Mac）
- 宿主内立体声 / 9.1.6 / Auro / FOA 听感
- `FRR_LISTENING_DEBUG_UI=OFF` 的 GUI 恢复（无 JUCE 编辑器）

E3 凹槽回退用独立探针确认（H3），**不在** `IsmSanityCheck` 里。

---

## Merge / Mac 打包清单

1. 先定 Listening-debug UI 是临时还是发版默认（H5）。
2. 同步 README / CHANGELOG / PR body 与 E2+E3（H6）。
3. `getName()` ASCII（H4），再在 Mac 上 `auval -v aufx FrRv FlRf`。
4. 发版脚本应 `codesign`（至少 ad-hoc）；公证仍需 Apple 账号。
5. 不要在 Linux CI 上假设 `c++` 能链 `libstdc++`；指明 `g++` 或装 clang 的 stdlib。
6. E1 HOA 尚未开始；不要把 FOA 写成 HOA。

---

## 建议修复顺序（仍不在本审查里做）

1. H1/H2 — 几何更新不要 reset FDN；修好握手（试听点击）
2. H3 — E3 凹槽回退 + 测试
3. H4/H5/H6 — 名称、默认 UI、文档
4. M3/M4 — debug UI attachment / Size 同步
5. M6 — session 加载后强制 rebuild
6. M10 — Fan/Wrap 用真实 `planShape`/`ceilingType` 测；补 D4 / host-map
