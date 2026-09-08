# VERIFY — H1–H6 / M6 / M11 / M5 @ `dda94ef`

只读复核。对象：PR #1 `cursor/full-reflection-reverb-plugin-774f` **HEAD `dda94ef325d4e3a1fded010cfee14607acd39d7f`**（`dd7d769` 之后还有文档 / session reload）。未改 DSP / UI。

`IsmSanityCheck` 在本机用 `g++-13`、`-DFULLREFLECTION_BUILD_PLUGIN=OFF` 编过并跑过：**All sanity checks passed.**（含 H1 tank 保留、H3 L-notch clamp、D1 corr=0.723、D2 mod corr=0.684、E2/E3/HOA。）

| ID | 声称 | 结论 |
|----|------|------|
| H1 | `3cc815a` geometry dirty 不再 wipe FDN tank | **PASS** |
| H2 | `2baac87` FDN length/config 入队，不与 audio process 竞态写 `length_[]` | **PASS**（残留：`setSurroundDecode` 仍无锁） |
| H3 | `ac68a43` 多边形 src/lis 钳位，不再静默鞋盒回退 | **PASS** |
| H4 | `2eda038` `getName()` ASCII | **PASS** |
| H5 | `dd7d769` official / `macos-build` 默认 debug UI OFF | **PASS** |
| H6 | `dda94ef` README/CHANGELOG/tooltips 跟上 E2/E3/E1 | **PASS**（1.2.0 编辑器小节残留一句 “Ceiling enum is visual”） |
| M6 | `dda94ef` `setStateInformation` 强制 geometry dirty/rebuild | **PASS** |
| M11 | HOA 输入仍只用 W，还是已修？ | **FAIL**（仍 W-only，未修） |
| M5 | `lateWidth` 是否作用于 surround/HOA？ | **FAIL**（仅立体声 Mid/Side；surround/HOA 不用） |

---

## H1 — PASS

`rebuildEarly()` 在 Src / Shape / Ceiling / β 路径只做 ISM `publish` + `queueConfig`；房间尺度变了走 `applyRoomScale`（入队改长度）。两者都不 `reset()` tank。

```234:254:Source/PluginProcessor.cpp
void FullReflectionReverbProcessor::rebuildEarly() noexcept
{
    ...
    if (scaleChanged)
        fdn_.applyRoomScale (fdnCfg);
    else
        fdn_.queueConfig (fdnCfg);
}
```

`fdn_.reset()` 只在 `releaseResources()`（`PluginProcessor.cpp:289–292`）。`FdnReverb::applyRoomScale` = `queueUpdate(cfg, true)`，注释写明不清 tank、不在此写 `length_[]`。`consumeQueuedUpdate()` 只改长度并把 `write_` wrap，不清 `lines_`。

测试：`applyRoomScale keeps FDN tail energy (no full-tank reset)` 通过。

## H2 — PASS（残留 surround 面）

消息线程：`queueUpdate` 写双缓冲 `queue_[1-live]`，再发布 `queueIdx_` / `queueGen_`。音频线程：`process()` 与 `processSurround()` 块首 `consumeQueuedUpdate()` 才写 `length_[]` / 部分 `cfg_`。

```228:233:Source/FdnReverb.cpp
void FdnReverb::process (...)
{
    ...
    consumeQueuedUpdate();
```

`setConfig` 仍只从音频线程 `applyLateConfig()` 调（late knobs）。声称的 length/config 握手已落地。

残留（原审查 Medium，不是这次声称的修复）：`setSurroundDecode()` 仍直接写 `surroundW_`（`FdnReverb.cpp:342–351`），`applyImmersiveRouting()` 可在 `numChannelsChanged` / `processorLayoutsChanged` 上与 `processSurround` 并发。

## H3 — PASS

`buildTaps` 对 polygonal plan 先 `clampIntoPlan`，`n2d<=0` 时只放一个已钳位源点，**不**回退鞋盒格点。`usedPolygonal` / `clampedToPlan` 会置位。`clampPositionsToRoom()` 也会把 APVTS XY 写回折线内。

```146:162:Source/ImageSourceEngine.cpp
        // Never fall back to the shoe-box lattice for polygonal plans.
        if (n2d <= 0)
        {
            imgs[0] = {};
            imgs[0].x = cfg.src.x;
            imgs[0].y = cfg.src.y;
            n2d = 1;
        }
        usedPoly = true;
        out.usedPolygonal = true;
```

测试：`L-notch buildTaps stays polygonal and reports clamp`、`L-notch ER is not a silent shoe-box fallback` 通过。

## H4 — PASS

```30:30:Source/PluginProcessor.h
    const juce::String getName() const override { return "Full Reflection Reverb"; }
```

宿主列表名 ASCII。文档仍可用中文产品名，与 `getName()` 无关。

## H5 — PASS

- `CMakeLists.txt:17`：`option(FRR_LISTENING_DEBUG_UI ... OFF)`
- `scripts/macos-build.sh:15`：`-DFRR_LISTENING_DEBUG_UI=OFF`
- `Source/UiMode.h:7–8`：未定义时 `#define FRR_LISTENING_DEBUG_UI 0`

官方默认是 v7e Plan，knob 面板需显式 `-DFRR_LISTENING_DEBUG_UI=ON`。

## H6 — PASS

当前时态不再写 「HOA \| Not yet」/ Vineyard 现用 bbox / 天花只绘制：

- README 中文：Shape = 折线墙镜像；天花进 Z 格 + 轻度 FDN 染色（`README.md:116,130`）。HOA2/3 = **Usable**（`README.md:205`）。
- README 英文：C1/E3 piecewise wall images；E2 ceiling DSP（`README.md:191`）。
- CHANGELOG 1.2.1：E2/E3/E1 + H1–H5（`CHANGELOG.md:3–13`）。1.2.0 用过去时 “were bbox” / “was drawing-only”。
- Tooltips（`PlanTypes.h:72–99,156–169`）：vineyard/L/polygon = wall image ER；天花 = Z lattice + scatter，不再写 drawing-only。

残留（不构成 FAIL）：`CHANGELOG.md:46` 1.2.0 编辑器油漆条仍写 “Ceiling enum is visual.”；README 中文表 `README.md:115` 「Fan/Wrap 另设平面/天花绘制」措辞偏旧，后文已纠正为 DSP。

## M6 — PASS

```768:779:Source/PluginProcessor.cpp
void FullReflectionReverbProcessor::setStateInformation (...)
{
    ...
            apvts.replaceState (...);
            geometryDirty_.store (true, std::memory_order_release);
            lateDirty_.store (true, std::memory_order_release);
            fdnRoomMean_ = -1.0f;
            if (sampleRate_ > 0.0)
                triggerAsyncUpdate();
}
```

会话重载会标脏几何 + late，并把 `fdnRoomMean_` 置 −1 以便尺度重算；已 prepare 则立刻 `rebuildEarly()`。

## M11 — FAIL（仍 W-only）

未修。Ambisonic 输入仍只取 W：

- `applyImmersiveRouting()`：`ambisonicACN0 = 1`，`isAmbisonicAcnAboveW` = 0；`isAmbisonicBus` 后 `inMixW_.fill(0)` 再只点亮 W（`PluginProcessor.cpp:565–585`）。
- `processSurround` 罐送：`earlyN_[0]`（W）only（`PluginProcessor.cpp:630–633`）。

README / CHANGELOG / PR #1 body 已诚实写 “W-only input”。输出 HOA2/3 encode 是完整的；输入不是。

## M5 — FAIL（lateWidth 仅立体声）

未修。`cfg_.lateWidth` 只在立体声 `FdnReverb::process()` 做 Mid/Side 缩放（`FdnReverb.cpp:251,324–335`）。`processSurround()`（9.1.6 / Auro / FOA / HOA）不读 `lateWidth`。

---

## IsmSanityCheck @ `dda94ef`

全绿。与审查相关的断言：

- `applyRoomScale keeps FDN tail energy (no full-tank reset)`
- `L-notch buildTaps stays polygonal and reports clamp`
- `L-notch ER is not a silent shoe-box fallback`
- vineyard / L / polygon ER ≠ shoe-box
- HOA2/3 encode + FDN 点亮；`stereo process() still has early energy after HOA tables`
- D1 corr=**0.723**；D2 mod corr=**0.684**

未跑 JUCE / VST3 / AU / `auval` / 宿主听感。
