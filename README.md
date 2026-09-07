# 全反射混响 / Full Reflection Reverb

Real-time stereo **VST3 + AU** plugin for macOS: early **Allen–Berkley shoe-box Image Source Method (ISM)** + late **Jot FDN**.

Acoustic **“full reflection”** here means *near-specular* room walls (reflection coefficient **β → 1**) in a rectangular shoe-box. It is **not** optical total internal reflection (TIR), and the plugin is not named or modelled as such.

Default room is a **non-cubic 6 × 4 × 3 m** box (W × D × H) so the image lattice is not periodic in a single delay — the usual source of “sweeping echo” / flutter.

---

## 中文

### 这是什么

「全反射混响」是一个面向 Mac 的立体声效果器（JUCE，VST3 / AU）。早期反射用 **Allen–Berkley 镜像声源法** 在鞋盒房间里算几何反射；后期混响用 **Jot 反馈延迟网络（FDN）** 接上衰减与高频阻尼。墙面默认 β ≈ 0.98（接近全反射，但仍有损耗），**不是**把整段混响都做成超高阶 ISM，也 **不是** 只用无损 FDN 冒充房间。

### 理论要点

1. **早期 · ISM（Allen–Berkley, 1979）**  
   声源 / 听者坐标与房间 `Lx, Ly, Lz`（米）。镜像格点：

   \[
   \mathbf{r}_{lmn}^{pqr}
   = \bigl((1-2p)x_s + 2l L_x,\; (1-2q)y_s + 2m L_y,\; (1-2r)z_s + 2n L_z\bigr)
   \]

   各墙命中次数为 \(|l-p|,|l|,|m-q|,|m|,|n-r|,|n|\)，阶数 \(N\) 为其和（默认 3，范围 2–5）。幅度 \(A = \beta^{\text{hits}} / (4\pi r)\)，延迟 \(r/c\)（\(c \approx 343\,\mathrm{m/s}\)）。分数延迟为 **3 阶 Lagrange**。空气吸收为轻度指数衰减 \(\mathrm{e}^{-\alpha r}\)。立体声：听者左右耳偏移（ITD / ILD）。早后期在约 50–80 ms 等功率交叉。

2. **后期 · Jot FDN**  
   16 条延迟线，**Hadamard** 酉反馈。逐线增益  
   \(g_i = 10^{-3 m_i / (T_{60} f_s)}\)，并加一阶高频阻尼。FDN 输入带预延迟 + 与早期最大/能量相关的交接时间，避免早期几何与后期尾巴抢能量。

3. **不要这样理解本插件**  
   - 不是纯高阶 ISM 当整段混响  
   - 不是无损 FDN 单独冒充「全反射房间」  
   - 不是光学全内反射（TIR）

### 扫频回声（sweeping echo）

高 β、规则镜像格点、尤其 **立方体房间** 时，反射到达时间呈高度谐波关系，扫频或噪声会听到金属「嗖」声 / flutter。缓解（默认已开）：

- 默认房间 **6×4×3 m（非立方）**
- **Randomize ISM**：对镜像**位置**做 ±0.08 m 确定性抖动（De Sena RIM，可关）

### 在 Mac 上编译 VST3 / AU

需要：Xcode、CMake ≥ 3.22、Git、网络（首次会 FetchContent 拉取 JUCE 8.0.10）。

**命令行（Release，推荐）：**

```bash
git clone https://github.com/shawnxxxqazwsx/Full_Reflection_Reverb.git
cd Full_Reflection_Reverb
chmod +x scripts/macos-build.sh && ./scripts/macos-build.sh
```

或手动：

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=10.13
cmake --build build --config Release -j$(sysctl -n hw.ncpu)

# 产物（路径随 CMake/JUCE 略有差异）
# VST3: build/FullReflectionReverb_artefacts/Release/VST3/Full Reflection Reverb.vst3
# AU:   build/FullReflectionReverb_artefacts/Release/AU/Full Reflection Reverb.component
# 宿主显示名：全反射混响
```

安装到系统插件目录（宿主才能扫描到）：

```bash
mkdir -p ~/Library/Audio/Plug-Ins/VST3 ~/Library/Audio/Plug-Ins/Components
cp -R "build/FullReflectionReverb_artefacts/Release/VST3/"*.vst3 \
      ~/Library/Audio/Plug-Ins/VST3/
cp -R "build/FullReflectionReverb_artefacts/Release/AU/"*.component \
      ~/Library/Audio/Plug-Ins/Components/
```

**Xcode 工程：**

```bash
cmake -B build-xcode -G Xcode -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
cmake --build build-xcode --config Release -j$(sysctl -n hw.ncpu)
# 或: open build-xcode/FullReflectionReverb.xcodeproj
```

`COPY_PLUGIN_AFTER_BUILD` 在 Apple 上为 ON，Release 构建后也可能自动复制到 `~/Library/Audio/Plug-Ins/`。

只需跑镜像时间自检、不编插件：

```bash
cmake -B build-tests -DFULLREFLECTION_BUILD_PLUGIN=OFF -DFULLREFLECTION_BUILD_TESTS=ON
cmake --build build-tests -j
./build-tests/IsmSanityCheck
```

### 宿主加载

1. 把 `.vst3` / `.component` 拷到上面的目录。  
2. 重启 DAW（Logic、Live、Reaper、GarageBand 等）。  
3. 在效果器列表里找 **全反射混响** / Full Reflection Reverb（分类 Reverb）。  
4. 插在立体声轨上。AU 若看不到：`killall -9 AudioComponentRegistrar` 后再开宿主；必要时用 `auval -v aufx FrRv FlRf` 校验。  
5. 本仓库在 Linux 上可编 VST3 做冒烟；**AU / 通用二进制 / 公证签名只能在 Mac 完成**。可选 ad-hoc：  
   `codesign --force --deep --sign - ".../Full Reflection Reverb.vst3"`

### 参数（默认）

| 参数 | 默认 | 说明 |
|------|------|------|
| Room W / D / H | 6 / 4 / 3 m | 鞋盒尺寸（非立方） |
| Source / Listener XYZ | 2, 1.5, 1.6 / 4.5, 2.8, 1.6 m | 声源与听者；房间缩小后会钳回墙内 5 cm |
| ISM order N | 3 | 2–5 |
| Wall β | 0.98 | 近镜面反射 |
| RT60 | 2.5 s | 后期 FDN 混响时间 |
| Early/Late mix | 0.42 | 0 = 仅早期，1 = 仅后期 |
| Dry/Wet | **30%** | 干湿比 |
| Pre-delay | 8 ms | 湿声预延迟 |
| HF damping | 0.35 | 后期高频阻尼 |
| Randomize ISM | **ON** | 打破规则格点 |
| Bypass / Output gain | off / 0 dB | 旁通与输出 |

宿主（Logic / Live / Reaper 等）自动化列表里的参数名是 **英文**（Room Width、ISM Order、Dry/Wet…）。中文只画在插件自定义界面上，并由 PingFang SC / Hiragino Sans GB 等 CJK 字体渲染，避免 VST3/AU 把非 ASCII 参数名显示成乱码。

实时线程：`processBlock` 不分配内存。ISM 抽头在消息线程重建，经双缓冲 + 代数握手再交给音频线程。

---

## English

### What it is

**全反射混响 / Full Reflection Reverb** is a Mac-ready stereo effect (JUCE 8, **VST3 + AU**). Early field: **Allen–Berkley image sources** in a shoe-box room. Late field: **Jot feedback delay network**. “Full reflection” means **near-specular walls (β → 1)**, not optical TIR.

The hybrid split is intentional:

- High-order ISM is **not** used as the entire reverb (cost + sweeping-echo).
- A lossless FDN is **not** used alone as a “full reflection room”.
- Naming and physics stay in **room acoustics**, not geometric optics.

### DSP

**Early — Allen–Berkley ISM**

- Source / listener positions, room `Lx, Ly, Lz` in metres.
- Image lattice with per-wall hit counts; amplitude \(A = \beta_{\mathrm{product}} / (4\pi r)\); delay \(r / c\) with \(c \approx 343\).
- Order \(N = 2\ldots 5\) (default 3). Direct sound is left on the dry path.
- Fractional delay: 3rd-order **Lagrange**, integer+weights packed on geometry commit.
- Mild air absorption \(\exp(-\alpha r)\).
- Stereo: ±8.75 cm ear offset (ITD + 1/r ILD). Source/listener are clamped 5 cm inside the box when the room shrinks.
- Anti sweeping-echo: **non-cubic default 6×4×3 m** and **Randomized ISM** (deterministic position/delay jitter), toggle **default ON**.

**Late — Jot FDN**

- 16 delay lines, **Hadamard** unitary feedback.
- \(g_i = 10^{-3 m_i / (T_{60} f_s)}\) plus one-pole HF damping.
- Input pre-delay + 50–80 ms early→late handoff (12 ms equal-power fade, gain matched near the crossover).

### Sweeping echo

Cubic rooms + high β make image arrival times nearly harmonic. Sweeps and noise then “zing”. Mitigations shipped on: **6×4×3 m** geometry and **Randomize ISM**. Turn randomize off if you want a stricter geometric lattice (and more flutter risk).

### macOS VST3 / AU build

Requirements: Xcode, CMake ≥ 3.22, Git, network (JUCE 8.0.10 via FetchContent).

```bash
git clone https://github.com/shawnxxxqazwsx/Full_Reflection_Reverb.git
cd Full_Reflection_Reverb
./scripts/macos-build.sh
# or:
cmake -B build -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=10.13
cmake --build build --config Release -j$(sysctl -n hw.ncpu)
```

Install:

```bash
mkdir -p ~/Library/Audio/Plug-Ins/VST3 ~/Library/Audio/Plug-Ins/Components
cp -R "build/FullReflectionReverb_artefacts/Release/VST3/"*.vst3 \
      ~/Library/Audio/Plug-Ins/VST3/
cp -R "build/FullReflectionReverb_artefacts/Release/AU/"*.component \
      ~/Library/Audio/Plug-Ins/Components/
```

Xcode generator:

```bash
cmake -B build-xcode -G Xcode -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
cmake --build build-xcode --config Release -j$(sysctl -n hw.ncpu)
```

On Apple, `COPY_PLUGIN_AFTER_BUILD` is enabled.

Headless ISM time check (no JUCE):

```bash
cmake -B build-tests -DFULLREFLECTION_BUILD_PLUGIN=OFF -DFULLREFLECTION_BUILD_TESTS=ON
cmake --build build-tests -j
./build-tests/IsmSanityCheck
```

### Host load

1. Copy VST3 / AU into `~/Library/Audio/Plug-Ins/VST3` and `.../Components`.  
2. Restart the DAW; scan plugins if needed.  
3. Insert **全反射混响** on a stereo track (Reverb category).  
4. AU validation: `auval -v aufx FrRv FlRf`.

### Parameters

See the Chinese table above. Defaults: **6×4×3 m**, **β = 0.98**, **order 3**, **RT60 = 2.5 s**, **wet = 30%**, **Randomize ISM on**.

Host automation lists use **English-only** AudioParameter names (`Room Width`, `ISM Order`, `Dry/Wet`, …). Bilingual / Chinese labels appear only in the custom GUI and are drawn with an explicit CJK face (PingFang SC on Mac).

### Layout

```
CMakeLists.txt
LICENSE                 MIT (plugin sources). JUCE is GPL/commercial — binaries that link JUCE must comply with JUCE’s licence.
Source/
  DspCommon.h
  ImageSourceEngine.h/.cpp   Allen–Berkley ISM, Lagrange, lock-free tap swap
  FdnReverb.h/.cpp           16-line Jot FDN, Hadamard
  Parameters.h               APVTS layout
  PluginProcessor.h/.cpp
  PluginEditor.h/.cpp
Tests/IsmSanityCheck.cpp     Tap times vs closed-form Allen–Berkley + FDN smoke
```

### Licence

Plugin sources: **MIT** (see `LICENSE`).  
JUCE is **not** MIT; using `FULLREFLECTION_BUILD_PLUGIN=ON` downloads JUCE under its own GPL/commercial terms.
