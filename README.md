# Lumora Veil

Real-time **VST3 + AU** plugin for macOS. **Early** = Allen–Berkley **ISM**. **Late** = Jot **FDN**. Default bus is **stereo**; hosts may also open 9.1.6 (Atmos + ITU), Auro 13.1, or AmbiX FOA / HOA2 / HOA3 (ACN+SN3D, VST3 ≤ 3OA, Scheme I MIMO).

Acoustic **“full reflection”** here means *near-specular* room walls (reflection coefficient **β → 1**) in a rectangular shoe-box. It is **not** optical total internal reflection (TIR), and the plugin is not named or modelled as such.

Default room is a **non-cubic 6 × 4 × 3 m** box (W × D × H) so the image lattice is not periodic in a single delay — the usual source of “sweeping echo” / flutter.

**Sessions and Dry/Wet.** New instances open at **100% wet** (send / aux). On an insert you hear no dry until you lower Dry/Wet. `getStateInformation` writes `frrStateVersion` 1 for a future migration; there is no legacy gain path. **Sessions saved before the 25 Hz wet high-pass and the K-weighted trims play the wet bus about 10 dB louder relative to dry and should be rebalanced.**

**Not in this release:** Scheme L, diffraction portals, a convolution main path, >3OA, object beds. Shipped editor is the knobs console (RT60, Dry/Wet, Early/Late, Scatter always visible). Plan / Elevation stays compiled and hidden (`FRR_LISTENING_DEBUG_UI` defaults **ON**).

---

## 中文

### 这是什么

**Lumora Veil** 是一个面向 Mac 的效果器（JUCE，VST3 / AU）。**早期**用 **Allen–Berkley 镜像声源法（ISM）** 算几何反射；**后期**用 **Jot 反馈延迟网络（FDN）**。默认总线是**立体声**；宿主也可以开 9.1.6（Atmos / ITU）、Auro 13.1，或 AmbiX FOA / HOA2 / HOA3（ACN+SN3D，Scheme I MIMO，VST3 ≤ 3OA）。墙面默认 β ≈ 0.98（接近全反射，但仍有损耗），**不是**把整段混响都做成超高阶 ISM，也 **不是** 只用无损 FDN 冒充房间。

本版**没有**：Scheme L、衍射 portal、卷积主路径、3OA 以上。出厂界面是旋钮台（RT60、Dry/Wet、Early/Late、Scatter 常驻）。Plan / Elevation 仍编译，默认隐藏（`FRR_LISTENING_DEBUG_UI` 默认 **开**）。

**会话与干湿。** 新实例默认 **100% 湿**（发送 / 辅助轨）。插在音轨上时，把 Dry/Wet 拉低之前听不到干声。`getStateInformation` 写入 `frrStateVersion` 1，方便以后迁移；没有旧增益路径。**这次 25 Hz 湿声高通和 K 计权补偿之前保存的工程，湿声相对干声大约响 10 dB，需要重新平衡。**

### 理论要点

1. **早期 · ISM（Allen–Berkley, 1979）**  
   声源 / 听者坐标与房间 `Lx, Ly, Lz`（米）。镜像格点：

   \[
   \mathbf{r}_{lmn}^{pqr}
   = \bigl((1-2p)x_s + 2l L_x,\; (1-2q)y_s + 2m L_y,\; (1-2r)z_s + 2n L_z\bigr)
   \]

   各墙命中次数为 \(|l-p|,|l|,|m-q|,|m|,|n-r|,|n|\)，阶数 \(N\) 为其和（默认 3，范围 2–5）。幅度按 **Habets 每墙连乘**：\(A = \beta_L^{n_{x0}}\beta_R^{n_{xL}}\beta_F^{n_{y0}}\beta_B^{n_{yW}}\beta_{\mathrm{fl}}^{n_{z0}}\beta_{\mathrm{c}}^{n_{zH}} / (4\pi r)\)，延迟 \(r/c\)（\(c \approx 343\,\mathrm{m/s}\)）。分数延迟为 **3 阶 Lagrange**。空气吸收按 ISO 9613-1:1993（固定大气：20 °C、50% RH、101.325 kPa）做距离衰减，只加在早期镜像上，不进 FDN 环路。旋钮 `airAbsorption` 仍是 1/m 的比例（默认 0.0012 = 1× ISO，0 旁路，Habets 幅度不变），不是 dB/m 的 α。一阶低通加一个高频搁架，宽带增益把 1 kHz 和 8 kHz 锁在 ISO 上，16 kHz 用来拟合搁架（测得 α 为 0.004665 与 0.105291 dB/m；10 m、默认旋钮时 |H|·g 仍是 0.99464 与 0.88584）。默认旋钮下 40 m / 16 kHz 从一阶的 +6.89 dB 收到 −0.00 dB，80 m / 16 kHz 从 +16.40 dB 收到 −0.01 dB。1 kHz 以下停在 1 kHz 的损失上；设计不允许 200 Hz 比 1 kHz 热过 1 dB。等效路径顶到 200 m 时，这个限制让高频短于 ISO：48 kHz、旋钮 0.02、12 m 时 16 kHz 大约短 33 dB，1 kHz 仍对准，100 Hz 相对 1 kHz 约 +1 dB。立体声：听者左右耳偏移（ITD / ILD）。早→晚窗口约 **50–80 ms**，**D3** 等功率余弦淡化 **18–28 ms**。交接增益按窗口内 ISM 能量与 \(10^{-3t/T_{60}}\) 混合（EDR）；FDN 最短线从目标 onset 里扣掉。默认 6×4×3 m、散射 0：早期能量在 **32 ms** 落到峰值的 1/4，D3 起点 **41 ms**、淡化 **18 ms**。最短线大约 46 ms，所以在它之前用一段最多 40 ms 的丝绒桥接补上（只加在最短线的输出上）。测得湿声在早期峰值（28 ms，−20.71 dB）之后最深到 52 ms 的 −32.68 dB，低 **11.97 dB**；淡化结束后 FDN 为 −19.06 dB、早期为 −200 dB。早期峰值那一格里后期能量不到早期的 1%。D′：功率互补 \(E_\mathrm{spec}=(1-s)E\) 留在早期，\(E_\mathrm{diff}=sE\) 经短 allpass 送进 FDN（inject 0.16，不用 FDN makeup 冒充散射）。

2. **后期 · Jot FDN**  
   16 条延迟线，**Hadamard** 酉反馈（没有跨线扩散项）。每条环路是一阶低架衰减（Välimäki、Prawda、Schlecht，IEEE SPL 31，2024，式 (6)，只要这一级，没有 1/3 倍频程 GEQ，也没有新参数）。直流增益是 T60 Low 的环路增益，奈奎斯特增益是 T60 High 旋钮的环路增益，交叉频率 4 kHz（不是论文里的 300 Hz 例子）。HF Damping 是后面单独的一阶低架：直流增益为 1，奈奎斯特才加上空气段的额外衰减；HF 为 0 且 keep 为 1 时这一级是直通，不会写进 T60 低架。延迟变长只把两个端点增益取 \(m_2/m_1\) 次方，不重做交叉频率。**HF 为 0 时 roomKeep 与 ceilKeep 都是 1**，房间尺寸和天花不再额外缩短空气段；这两项在 HF 升到默认 0.28 时回到旧公式，并且与 a915317 的数值一致。HF 不再把空气段钉在约 1 s。RT60 是中频 T60（大致对应 ISO 3382 的 T_mid）；HF Damping 缩短高频。经 `processBlock`、出厂默认下 500 Hz–1 kHz 的 T30 为 3.117 s，6–10 kHz 为 2.074 s，宽带参考为 2.494 s。宽带只作参考：FDN 上出厂 HF 0.28、调制 30% 为 **2.509 s**（`IsmSanityCheck` 窗口 2.50–2.72 s；12 ms 丝绒注入不改环路增益，−5…−35 dB 拟合从 2.651 s 移到这里）。注入处有一段能量归一的丝绒噪声（Td = 0.5 ms，最长 12 ms，在 `prepare` 里建好）。起始 30 ms 的 Abel 回声密度从 **0.046** 到 **0.390**。不调制的左右相关仍是 **0.570**，调制后 **0.509**，都高于 0.50。HF 为 0、旋钮 3.20 s 时，Schroeder T30（−5…−35 dB）宽带为 3.317 / 3.289 / 3.290 s（调制 0 / 30% / 100%），6–10 kHz 为 3.326 / 3.296 / 3.301 s（与改低架之前相同）。大房间穹顶、HF 0 的 6–10 kHz T30 是 3.326 s（低架在两端增益相等时退回原来的常数增益，这个数字没变）；同一穹顶 HF 0.28 是 1.679 s。调制是延迟游移（100% 峰值 0.25 ms，最快线约 1.9 音分），深度约 32 ms 爬升；调制读数是一阶 Thiran 全通。30% 的 6–10 kHz T30 比调制 0 低 0.9%。RT60 拉长时延迟间距略拉开（增益按拉长后的长度算）。单声道注入保留一小段共模，用来维持 Mid 声像。环路吸收里有一个 8 Hz 一阶高通，去掉 Hadamard 全 1 模式的直流共振；25 Hz 湿声高通仍是安全网。 RT60 3.2 s 时，它把 31.5 Hz 的 T60 缩短大约 15%（约 2.71 s），63 Hz 大约 4%，125 Hz 以上可以忽略。没有另加吸收去掩盖这一点。立体声走独立 `process()`；9.1.6 / Auro 为扬声器床解码，早期进 FDN 的是声像平移前的单声道镜面和（与立体声 0.5·(L+R) 同一项），不是 \(\sum / \sqrt{N}\)；FOA/HOA 后期为 **Scheme I MIMO**（AmbiX ACN+SN3D，VST3 ≤ 3OA）。单声道/立体声进 Ambisonic 时，干声按 SN3D 编码（单声道只有 W，立体声约 ±30°），Late Width 走 HOA 的 Y，不走扬声器床的均值展开。

3. **不要这样理解本插件**  
   - 不是纯高阶 ISM 当整段混响  
   - 不是无损 FDN 单独冒充「全反射房间」  
   - 不是光学全内反射（TIR）  
   - 没有 Scheme L、没有衍射 portal、没有卷积主路径  
   - **没有输出限幅，也没有软削波。** 热输入、2×2×2 m、RT60 8 s、全早期、Output +12 dB 时，峰值可以到立体声 +18.60 dBFS、Auro 13.1 +13.83 dBFS、HOA3 **+21.22 dBFS**。同一房间、默认 Early/Late、HOA3：Output 0 dB 为 **+8.79 dBFS**，Output +12 dB 为 **+20.79 dBFS**。增益 0 的矩阵最响是 **+10.12 dBFS**（HOA3，RT60 0.30 s，大房间，−8 dBFS）。请自己做增益分配。

4. **湿声电平**  
   100% 湿声在出厂设置下比编码干声大约低 1 LU。旋钮补偿 `wetSettingGain` 只由参数算出（不是跟信号的自动增益），30 ms 平滑，默认增益为 1。五档 K 计权补偿和各总线的 R 没有重拟合。后期三条偏响曲线叠在一起时，功率再除以 \(1+3.98\cdot\mathrm{excess}\)（三条里任何一条停在默认值，除数就是 1）。立体声的大厅早期锚点是 0.080，其它总线仍是 0.041。网格因此靠近 −1 LU：立体声 −2.86…−0.74 LU（默认 −1.29），9.1.6 −1.31…−0.39（−1.05），HOA3 −1.87…−0.64（−0.90，仅 W +0.03），ITU −1.20…−0.35（−0.93），Auro −1.78…−1.00（−1.59），FOA −1.82…−0.72（−0.87），HOA2 −1.89…−0.68（−0.89）。测试窗口仍是 −4.50…+2.15 LU，没有放宽；W 通道上限仍是 +0.25 LU。空气吸收不进这条增益。立体声在旋钮 0 上是 −1.19 / −0.17 LU（默认房间 / 大厅早期），在 0.02 上是 −1.55 / −2.95 LU，都在同一窗口里。它不随输入电平变化；立体声默认湿干差在各电平上都是 −1.29 LU。Size 锚点含该预设的墙面 β 和声源/听者位置，单独拧 Wall Beta 不会被这条增益跟上。LFE 不乘这档增益。Auro 13.1 用自己的早期/后期功率比 2.310。钳位注释与代码一致，都是 ±30 dB。

### 扫频回声（sweeping echo）

高 β、规则镜像格点、尤其 **立方体房间** 时，反射到达时间呈高度谐波关系，扫频或噪声会听到金属「嗖」声 / flutter。缓解（默认已开）：

- 默认房间 **6×4×3 m（非立方）**
- **Randomize ISM**（默认开）：对镜像**位置**做 ±0.08 m 确定性抖动（De Sena RIM）。用扫频或军鼓在 Bathroom-ish / 近立方体房间里开关对比：关=金属扫频，开=扫频被拆散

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
# VST3: build/FullReflectionReverb_artefacts/Release/VST3/Lumora Veil.vst3
# AU:   build/FullReflectionReverb_artefacts/Release/AU/Lumora Veil.component
# Host display name: Lumora Veil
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
3. 在效果器列表里找 **Lumora Veil**（分类 Reverb）。若列表里还留着旧的 **Full Reflection Reverb**，删掉旧的 `.vst3` / `.component` / Standalone，避免同一个插件出现两次。  
4. 插在立体声轨上。AU 若看不到：`killall -9 AudioComponentRegistrar` 后再开宿主；必要时用 `auval -v aufx FrRv FlRf` 校验。  
5. 本仓库在 Linux 上可编 VST3 做冒烟；**AU / 通用二进制 / 公证签名只能在 Mac 完成**。可选 ad-hoc：  
   `codesign --force --deep --sign - ".../Lumora Veil.vst3"`

### 参数（默认）

| 参数 | 默认 | 说明 |
|------|------|------|
| Room W / D / H | 6 / 4 / 3 m | 鞋盒尺寸（非立方）。范围 **W/D 2–24 m**、**H 2–14 m**（覆盖约 2 m 小隔间到 20 m+ 大厅，20 m 上限原先顶死） |
| Source / Listener XYZ | 2, 1.5, 1.6 / 4.5, 2.8, 1.6 m | 声源与听者；房间缩小后会钳回墙内 5 cm |
| ISM order N | 3 | 2–5 |
| **Size**（ROOM） | Studio Live ★ | 12 个鞋盒 + 8 个 Fan/Wrap。只写房间 / 坐标 / β。**不写 RT60**（表内秒数只是建议，编辑器会标明 not applied） |
| Plan Shape / Ceiling Type | Shoe-box / Flat | Shape 会重建早期：鞋盒/走廊精确格点；Fan/Ellipse/Horseshoe/Vineyard/L/Polygon 为折线墙镜像（近似）。天花进 Z 格 + 轻度 FDN 染色 |
| Wall β | 0.98 | 近镜面反射；六面默认跟它走 |
| Wall Beta Left/Right/Front/Back/Floor/Ceiling | 0.98 | 每墙相对 trim（ROOM PLAN → Per-wall β；宿主可自动化） |
| Scatter | **0.30** | 功率互补 s(f)：早期留 (1−s)，FDN 拿走 s。0 = 旧镜面。不是 Randomize ISM |
| Air Absorption | 0.0012 /m | ISM 路径空气吸收强度（Reflections 页） |
| RT60 | **3.20 s** | 中频 T60（大致 ISO 3382 的 T_mid），范围 **0.30–8 s**。HF Damping 缩短高频。宽带 2.66 s 只是参考。Size **不写**这个旋钮 |
| Early/Late mix | **0.70** | 0 = 早期，1 = FDN 尾。湿声早期再乘 `earlyWetGain` |
| Dry/Wet | **100%** | 干湿比。新实例全湿（发送 / 辅助轨）；插在音轨上时，拉低之前没有干声。已保存的工程保留原值。**本次湿声高通和 K 计权补偿之前的工程，湿声相对干声大约响 10 dB，需要重新平衡。** 旋钮，不是推子 |
| Late Width | **1.20** | 后期立体声 Side、扬声器床展开、HOA Y。不是房间宽度（米） |
| Pre-delay | 8 ms | 湿声预延迟。早期和后期都延迟这么多（后期另外还有 50–80 ms 交接） |
| HF damping | **0.28** | 只缩短约 4 kHz 以上的空气段。0% 时房间/天花不再额外缩短（测得穹顶 6–10 kHz T30 为 3.308 s，旋钮 3.20 s）。0.28 与旧空气段公式一致 |
| Modulation | **0.30** | 延迟线游移。0 = 整数抽头；100% 峰值 0.25 ms（约 1.9 音分），深度约 32 ms 爬升。调制读数是一阶 Thiran 全通。反馈矩阵是酉 Hadamard |
| Randomize ISM | **ON** | 打破规则格点 |
| Bypass / Output gain | off / 0 dB | 旁通与输出 |

出厂界面是旋钮台，不是 Plan。Dev（镜像计数、EDC dump、Focus 元数据）默认关闭。EDC dump 不是产品控件。显示或隐藏 UI 不改音频。

宿主自动化列表与插件 GUI 内的控件文字均为 **英文**（Room Width、ISM Order、Dry/Wet…），产品名是 ASCII 的 **Lumora Veil**，避免 VST3/AU 及部分 Mac 字体把非 ASCII 显示成乱码。

**Size 预设**（只改 `roomWidth/Depth/Height`、`src/lis XYZ`、`wallBeta`；**不改 `rt60`**。表内 RT60 是建议值，选 Size 不会把正在听的衰减打回 0.35–4.5 s。鞋盒行另把 Shape 设为 Shoe-box/Corridor、天花 Flat。Fan/Wrap 行再写 `planShape` / `ceilingType`）。**也不改** `ismOrder`、`randomizeIsm`（建议保持 On）、`earlyLateMix`、`dryWet`、`preDelay`、`hfDamping`、`outputGain`、`bypass`。近镜面组标 ★。`planShape` 会脏几何：Fan / Ellipse / Horseshoe / Vineyard / L / Polygon 用折线墙镜像（C1/E3，不是轮廓缩放）；鞋盒/走廊仍是精确格点。凹槽外的声源会钳回折线内，不会静默变回鞋盒。天花曲线进 DSP（E2：有效 Lz + scatter + 轻度 FDN 色，不抬 `airAbsorption`）。

**Fan/Wrap Size**（包围盒仍是房间尺寸；所列 Shape 均有对应早期近似）：

| 菜单 | Shape | Ceiling | W×D×H | β | RT60 建议 |
|------|-------|---------|-------|---|------|
| Fan Intimate ★ | Fan Hall | Dome | 9×7×6 | 0.97 | 2.00 |
| Fan Lyric ★ | Fan Hall | Barrel Vault | 12×9×8 | 0.98 | 2.50 |
| Symphony Wrap ★ | Vineyard Wrap | Dome | 16×12×10 | 0.96 | 2.80 |
| Symphony Main ★ | Vineyard Wrap | Wide Barrel | 18×13×11 | 0.97 | 3.20 |
| Fan Arena ★ | Fan Hall | Dome | 20×14×12 | 0.985 | 4.00 |
| Fan Chamber | Fan Hall | Flat | 7×5.5×4.5 | 0.94 | 1.40 |
| Ellipse Court ★ | Ellipse | Dome | 11×8×7 | 0.975 | 2.30 |
| Vineyard Studio ★ | Vineyard Wrap | Barrel Vault | 10×8×5.5 | 0.95 | 1.80 |

| 菜单 | W×D×H | β | RT60 建议 |
|------|-------|---|------|
| Vocal Booth | 2.4×2.0×2.3 | 0.88 | 0.35 |
| Iso Booth | 2.6×2.1×2.4 | 0.90 | 0.45 |
| Control Room | 5.5×4.2×2.8 | 0.92 | 0.55 |
| Studio Live ★ | 6.0×4.0×3.0 | 0.98 | 2.50 |
| Tracking Room ★ | 8.0×6.5×3.5 | 0.97 | 1.80 |
| Scoring Stage ★ | 14.0×11.0×8.0 | 0.96 | 2.20 |
| Concert Hall ★ | 18.0×12.0×10.0 | 0.95 | 2.80 |
| Cathedral-ish ★ | 20.0×14.0×12.0 | 0.985 | 4.50 |
| Corridor | 12.0×2.4×2.6 | 0.94 | 1.20 |
| Bathroom-ish ★ | 3.2×2.2×2.5 | 0.99 | 1.10 |
| Garage | 7.0×5.0×2.5 | 0.93 | 0.90 |
| Chamber ★ | 4.5×3.2×3.8 | 0.975 | 1.60 |

`wallBeta` 仍是编辑器上的总控：每面 \(\beta_i = \texttt{wallBeta}\times(\texttt{wallBetaFace}_i/0.98)\)。六面默认 0.98 时，拉 Wall Beta 等于六面一起变。

**试听（Mac Standalone / 宿主）：** 新实例为 Dry/Wet 100%、Early/Late 0.70、Scatter 0.30、RT60 3.20 s、Late Width 1.20，Randomize ISM 开。已保存工程的 Dry/Wet 不变。军鼓/拍手 + 粉红噪声扫频。Vocal Booth / Control Room 听 50 ms 附近不要空、不要轰；Studio Live ★ 听后期 Mid 仍在；Bathroom-ish ★ 开关 Randomize 对比扫频回声；Cathedral-ish ★ 听 70–80 ms 接缝不要金属、高频不要炸。拉低 Wall β 应让后期早期变稀；声源拉远应变暗而不是发糊。同一 W×D×H 下把 Shape 切到 Fan Hall / Ellipse / Horseshoe / Vineyard / L-Shape / Polygon，早期时延和方向应能听出变化（近似，不是光学级）。Corridor 必须仍对齐鞋盒。天花 Flat vs Dome：穹顶镜像略晚/略弱，尾略暗，HF 保持 0.35 不应双倍发闷。

实时线程：`processBlock` 不分配内存。ISM 抽头在消息线程重建，经双缓冲 + 代数握手再交给音频线程。

---

## English

### What it is

**Lumora Veil** is a Mac-ready effect (JUCE 8, **VST3 + AU**). **Early** field: **Allen–Berkley image sources**. **Late** field: **Jot feedback delay network**. Default I/O is stereo; immersive buses are optional (see below). “Full reflection” means **near-specular walls (β → 1)**, not optical TIR.

The hybrid split is intentional:

- High-order ISM is **not** used as the entire reverb (cost + sweeping-echo).
- A lossless FDN is **not** used alone as a “full reflection room”.
- Naming and physics stay in **room acoustics**, not geometric optics.
- **Not shipped:** Scheme L, diffraction portals, a convolution main path, >3OA.

### DSP

**Early — Allen–Berkley ISM**

- Source / listener positions, room `Lx, Ly, Lz` in metres.
- Image lattice with **per-wall** hit counts; amplitude \(A = \beta_{\mathrm{product}} / (4\pi r)\) using the six face coefficients (Left/Right/Front/Back/Floor/Ceiling). `wallBeta` remains the editor-facing global; each face trim (ROOM PLAN → Per-wall β) is about 0.98: \(\beta_i = \texttt{wallBeta}\times(\texttt{face}_i/0.98)\).
- Order \(N = 2\ldots 5\) (default 3). Direct sound is left on the dry path.
- Fractional delay: 3rd-order **Lagrange**, integer+weights packed on geometry commit.
- Frequency-dependent air follows ISO 9613-1:1993 at a fixed atmosphere (20 °C, 50% RH, 101.325 kPa). It is applied on the early taps only, not inside the FDN loop. `airAbsorption` (0…0.02, default 0.0012 /m, host-automatable, hidden) is a **1/m scale**, not α in dB/m. 0 bypasses (pole 0, gain 1, shelf identity, Habets exact). 0.0012 means 1× ISO. A one-pole plus a high shelf and a broadband gain matches \(10^{-\alpha r \cdot\mathrm{scale}/20}\) at 1 kHz and 8 kHz, and the shelf is fit at 16 kHz (α = 0.004665 and 0.105291 dB/m). At 10 m and the default knob, |H|·g is still 0.99464 and 0.88584. At the default knob, 40 m / 16 kHz moved from +6.89 dB (one-pole, under-absorbed) to −0.00 dB, and 80 m / 16 kHz from +16.40 dB to −0.01 dB. Below 1 kHz the level stays at the 1 kHz loss. The fit rejects a shelf or pole that would leave 200 Hz more than 1 dB hotter than 1 kHz. When the equivalent path hits the 200 m design clamp, that limit leaves the highs short of ISO: at 48 kHz, knob 0.02 on a 12 m path, 16 kHz is about +33 dB short, 1 kHz stays on ISO, and 100 Hz is about +1 dB versus 1 kHz. `wetSettingGain` does not include this absorption.
- Stereo: ±8.75 cm ear offset (ITD + 1/r ILD). Source/listener are clamped 5 cm inside the box when the room shrinks.
- Anti sweeping-echo: **non-cubic default 6×4×3 m** and **Randomized ISM** (deterministic position/delay jitter), toggle **default ON**.
- Factory **Size** combo: 12 shoe-box + 8 Fan/Wrap rows. Writes room / positions / `wallBeta` only. **Does not write `rt60`** — the table value is a suggestion, shown next to the menu, so a Size pick cannot wipe a listening RT60. Fan/Wrap also set `planShape` / `ceilingType`. **C1 / E3 / B:** Fan / Ellipse / Horseshoe / Vineyard / L-Shape / Polygon use piecewise-linear wall images in XY (plus shoe-box floor/ceiling). An image is kept only if it is **Valid** (hit on that wall) **and** **Visible** (path segments hit no other face). Invalid/occluded paths are dropped — never a silent shoe-box fallback. The product walk is BFS (visit cap 4096, inaudible branches pruned). The old DFS walk is kept only for comparison. L-shape occlusion is segment blocking, not diffraction. A second wall with the same cardinal direction uses the global β, not that face's trim. Alcoves keep local identity (nearest-wall clamp). Shoe-box / corridor stay on the exact Allen–Berkley lattice. **E2 / C:** ceiling type stretches the Z lattice, scatters ceiling hits, and applies Barron-style early efficiency so overhead ER does not stack with 1/r + makeup. `ceilingFocus` (host) is ER-only concave focus (dome > barrel); `ceilingAim` mixes overhead vs lateral. Mild FDN `ceilingColor` only (not a concave-mirror tank; not extra `airAbsorption`). Not optical-grade.

### Immersive buses (9.1.6 + Auro 13.1 + FOA / HOA)

Default layout is still **stereo in / stereo out**. Stereo stays on `process()` (ISM L/R ears + Mid/Side FDN), not the HOA tank. 1.2.4 stretches the long FDN lines with RT60, lifts the tail level, and smears stereo Side after the tank. It does not replace the stereo entry.

| Layout | Status | Notes |
|--------|--------|--------|
| Mono in → stereo out | Yes | Same as 1.1.0 |
| Stereo | Yes (default) | Standalone builds stay here |
| Atmos 9.1.6 (`create9point1point6`) | **Usable** | Early images use a 4-speaker amplitude pan onto the bed/height (energy ≈ 1, no LFE); FDN lines decoded across 16 speakers, quiet LFE |
| ITU 9.1.6 | Usable | Same engine; host channels remapped by type (`leftSurround`/`leftCentre` aliases) |
| Auro-3D 13.1 | **Usable** | 7.1 + 5 height (30°) + VOG. Typed 14-channel set (`topFrontCentre`, `topMiddle`). Not 7.1.6 |
| Ambisonic FOA (`ambisonic(1)`) | **Usable** | **AmbiX ACN+SN3D**. Early: image dir → W Y Z X (ISM still from W). Late: **Scheme I MIMO** — all 4 ACN in → 16-line FDN → FOA out. Stereo-in→FOA-out still uses the mono-in surround decode |
| Ambisonic HOA2 / HOA3 (`ambisonic(2)` / `ambisonic(3)`) | **Usable** | 9 / 16 ch **AmbiX ACN+SN3D**. **Scheme I MIMO:** full-order in → 16-line Hadamard FDN → HOA out. ISM early still from W, then all early ACN fade into the MIMO send (D3). **VST3 ≤ 3OA.** Distinguished from 9.1.6 by channel types |

**Host limitations:** Logic / Pro Tools / Nuendo / Reaper can ask for 9.1.6 if the session bed matches. Auro 13.1 needs a host that will instantiate the 14-channel typed set (Nuendo / some Pyramix / Reaper custom). FOA/HOA need a host that instantiates JUCE `ambisonic(n)`. Many hosts (Live, GarageBand, this repo’s Linux Standalone) stay stereo and never call the surround path. VST3 must be scanned after a rebuild. No object / 4th-order render. `binauralMonitor` remains an APVTS id so saved sessions still load. The processor does not read it. There is no main-bus binaural DSP.

Host IDs: `planShape` and `ceilingType` are **geometry-dirty** (rebuild ISM taps; FDN tank is not reset — H1). Room-mean FDN length retune is queued and applied at the next `process()` / `processSurround()` block start (H2). Face β IDs are editor-visible. `scatter` is geometry-dirty (s(f) specular/diffuse split). `fdnInject` is live (default 1 = the documented 0.16 early feed). `matL…matCeil` / `t60Lo` / `t60Hi` are materials / T60(f) — distinct from `ceilingColor` / Focus / Aim. Neutral + 1.0 = identity.

**Late — Jot FDN**

- 16 delay lines, **Hadamard** unitary feedback (no cross-line diffusion term). FOA/HOA-in uses the same tank as **Scheme I MIMO** (ACN+SN3D encode → lines → decode). Stereo and speaker beds stay on the isolated `process()` / mono-in `processSurround()` paths. **Late Width** widens stereo Side, spreads a speaker bed (LFE stays quiet), and raises HOA Y. Mono/stereo into an Ambisonic bus uses that HOA law, never the bed mean. Dry mono into Ambisonics is W only; stereo dry is two SN3D sources at about ±30°. Mono dry into a bed goes to centre.
- Each delay line is a first-order low-shelf attenuation filter (Välimäki, Prawda, Schlecht, IEEE SPL 31, 2024, eq. 6 — that pre-filter only, no third-octave GEQ and no new parameter). DC gain is \(g_{i,\mathrm{lo}} = 10^{-3 m_i / (T_{60,\mathrm{lo}} f_s)}\), Nyquist gain is \(g_{i,\mathrm{knob}} = 10^{-3 m_i / (T_{60,\mathrm{hi,knob}} f_s)}\), crossover 4 kHz. That is the existing low/high boundary, not the paper's 300 Hz example. \(T_{60,\mathrm{lo}} = \mathrm{RT60}\times\texttt{t60Lo}\). \(T_{60,\mathrm{hi,knob}} = \mathrm{RT60}\times\texttt{t60Hi}\). A second shelf, same crossover, is HF damping: DC gain 1, Nyquist gain \(g(T_{60,\mathrm{hi}})/g(T_{60,\mathrm{hi,knob}})\). It is unity when HF damping is 0 and the keeps are 1, so that shortening is not inside the T60 shelf. A longer delay raises both endpoint gains to \(m_2/m_1\) and does not redesign the crossover. \(T_{60,\mathrm{hi}} = \mathrm{RT60}\times\texttt{t60Hi}\times\) HF damping. **HF damping 0% sets roomKeep and ceilKeep to 1** (no extra room-size or `ceilingColor` shortening). Those keeps fade to the pre-batch formulas and match them exactly at the default HF 0.28 and above. HF damping does not freeze the air band near 1 s. RT60 is the mid-frequency T60 (roughly ISO 3382 T_mid); HF Damping shortens the highs. With HF at 0 and the knob at 3.20 s, Schroeder T30 is broadband 3.317 / 3.289 / 3.290 s and 6–10 kHz 3.326 / 3.296 / 3.301 s at modulation 0 / 30% / 100% (same prints as before this shelf: equal gains collapse it to a constant). Through `processBlock` at the shipped defaults the 500 Hz–1 kHz T30 is **3.117 s** (±10% of 3.2 s in `FrrDspBatch1`), 6–10 kHz is **2.074 s**, and broadband is **2.494 s**. Factory broadband T30 is **2.509 s** (`IsmSanityCheck` window 2.50–2.72 s). The 12 ms velvet inject does not change the loop gain; it moves this −5…−35 dB fit from 2.651 s. HF damping multiplies only the air band by `hfKeep = 1/(1+2.6·hf)` (0.579 → `t60Hi` 1.852 s), and one −5…−35 dB slope on the full-band energy lands between the body and that air band. A large dome at HF 0 measures 6–10 kHz T30 3.326 s (unchanged: equal T60 knobs and HF 0 collapse the shelf to the old constant gain); the same dome at HF 0.28 measures 1.679 s. Modulation is a delay excursion (0.25 ms peak at 100%, about 1.9 cents on the fastest line), ramped over 32 ms. The modulated read is a first-order Thiran allpass. 6–10 kHz T30 at modulation 30% is 0.9% below modulation 0. A long RT60 stretches lines 6–15 (`fdnLineStretch`, ~1.66 at 8 s) even when room scale is already at its 2.40× cap; the buffer is 2.40×1.85. Lines 0–5 stay near the handoff. Gains use that length, and `lateTailLift` raises the intercept (1 at 2.5 s, ~1.45 at 8 s) without changing the slope. Stereo late L/R each run a short allpass (surround / HOA do not). Mono inject keeps a common term so the Mid image stays. An 8 Hz one-pole high-pass inside the loop absorption removes the Hadamard all-ones resonance; the 25 Hz wet high-pass stays a safety net. At RT60 3.2 s that high-pass shortens T60 by about 15% at 31.5 Hz (about 2.71 s) and about 4% at 63 Hz. From 125 Hz up the cost is negligible. There is no extra absorption compensating it. Speaker-bed ER into the tank is the pre-pan specular mono sum, the same 0.5·(xL·gL + xR·gR) stereo injects, not a sum of the panned speakers. With scatter 0, (inject 1 − inject 0) / inject 0 versus stereo is within 1.5 dB on 9.1.6 and Auro 13.1 (measured +0.35 to +0.44 dB after the 25 Hz wet high-pass and the 8 Hz loop blocker). The compared figure cancels a common listening-bus makeup. Raw inject=1 versus stereo is about **−2.67 dB** (9.1.6) and **−3.21 dB** (Auro): **reference only, includes trim**. `inputScale_ = 0.56 × handoffGain`. The RT60 parameter range is **0.30–8 s**. After the ER/late wet sum, a 25 Hz Butterworth high-pass is a safety net for the FDN DC resonance: the Hadamard +1 eigenvector circulates with only the absorption loss, so a DC mode builds in the tank. A K-weighted makeup (`kWetTrimStereo` +19.36 dB, `kWetTrimBed` +21.03 dB, `kWetTrimFoa` +22.91 dB, `kWetTrimHoa2` +23.22 dB, `kWetTrimHoa3` +23.37 dB) then puts 100% wet within 0 to −3 LU of the encoded dry (stereo −1.29 LU, 9.1.6 −1.05 LU, ITU −0.93 LU, Auro −1.59 LU, FOA −0.87 LU, HOA2 −0.89 LU, HOA3 −0.90 LU; W-only FOA −0.43, HOA2 −0.12, HOA3 +0.03, with BS.1770 side/wide weights on the beds). LFE does not take that gain. Bypass writes that same encoded dry (stereo into HOA is not a raw L/R passthrough). IN/OUT/ER/LATE meters follow the wet bus after the K-weight trim and the knob-derived setting compensation. A constant-power dry/wet norm is unity at 0% and at the 100% default, and is +2.77 dB at a 38% mix (measured stereo −0.32 LU versus encoded dry). New instances open fully wet for a send; on an insert there is no dry until Dry/Wet is lowered. A saved session keeps its stored Dry/Wet. Sessions saved before the high-pass and K-weighted trim play the wet bus about 10 dB louder relative to dry and should be rebalanced. `getStateInformation` writes `frrStateVersion` 1; there is no legacy gain path. `outputGain` stays −24…+12 dB, default 0. There is no limiter and no soft clipper. Worst-case peaks, and the knob-derived loudness compensation, are in **Output level** below. At 44.1 kHz and 96 kHz the stereo 100% wet offset is −1.22 LU and −1.20 LU, and the 500 Hz–1 kHz T30 is 3.117 s and 3.174 s.
- Input pre-delay + **50–80 ms** early→late handoff. `tMix` is the first 4 ms EDR bin in that window whose remaining ISM energy drops to ≤45% of the total (else 80 ms). **D3** equal-power cosine fade is **18–28 ms** by `roomMean` (`fade0 = tMix − fade/2`). Parallel ER∥FDN: `fdnIn = dry + kEarlyFdnInject * (ER_spec + smeared_diff + last_spec)` with **`kEarlyFdnInject = 0.16`** (historical early feed; scale stays 0.16 — **no FDN makeup as fake scatter**). D′ is a **power-complementary** split (\(\sqrt{1-s}\) / \(\sqrt{s}\) on the buses): \(E_\mathrm{spec}=(1-s)E\) on the ER branch, \(E_\mathrm{diff}=sE\) through a short 4-stage allpass smear into the tank. Last-order remaining spec+diff also feed FDN when \(s>0\) (not ER-only). \(s=0\) is the old bus. Two-tier: ceiling arrivals scatter a bit more than walls. `scatter` ≠ Focus ≠ `ceilingColor`. Schroeder EDC must have **no step** in the D3 handoff band. Conservation vs the fade allows ε (`handoffGainFromEdr` already compresses bandEnergy; FDN `inputScale_ = 0.56 * handoffGain`). FDN gain compresses high-β makeup and boosts short RT60 so the join does not hole out. The six shortest FDN lines stay near 45–55 ms even in large rooms so onset can still meet the fade. Export/debug: ER-only, FDN-only (pre/post fade), Full broadband Schroeder EDC (`EdcExport.h`).
- **Velvet inject and the late bridge.** The mono inject (after the fractional pre-delay, before `inputScale_` and the lines) is a deterministic sparse ±1 FIR built in `prepare` (LCG seed `0x51F1E7`, no audio-thread RNG). Spacing Td = 0.5 ms, first tap at index 0, tank uses taps inside the first 12 ms, amplitude \(1/\sqrt{N}\) so the FIR energy is 1. Lines 0–5 stay bare. Abel echo density η on the first 30 ms of FDN energy goes **0.046 → 0.390**. Unmodulated L/R correlation stays **0.570**; modulated is **0.509**. Both stay above 0.50. The shortest line is still about 46 ms, so the tank cannot start in the hole after early energy dies. A parallel velvet reads the pre-delay buffer and is added on the shortest line’s output, spanning at most the last 40 ms before that onset (if the gap is longer, only those 40 ms are filled). Drive is the same per-tap amplitude as the tank, times that line’s previous one-pole first-arrival weight (low-band gain blended with the HF-damped air gain; not the shelf’s b0), `inMix`, `inputScale_`, and a fixed trim of 1.35. It is off when `takeoverSeconds < 0` or velvet is off. On the default 6×4×3 m room, scatter 0, RT60 3.2 s, pre-delay 8 ms, Early/Late 0.70: takeover **32.00 ms**, fade0 **41.00 ms**, fade **18.00 ms**. `IsmSanityCheck` prints 4 ms bins and requires the wet energy after the early peak to stay within 13.5 dB, no later bin more than 1.5 dB above that peak, the late field under 1% of the early energy in the peak bin, and the FDN holding the energy after the fade.

### Output level

The plug-in **does not limit and does not soft-clip**. Output can exceed 0 dBFS. Gain-stage the send or the track. `outputGain` is still −24…+12 dB, default 0, and it is applied on top of everything below.

**Worst case, 100% wet, no limiter.** Pink, 3 s, input **−8 dBFS RMS** (10 dB above the −18 dBFS listening level), a true **2×2×2 m** room (source and listener clamped 5 cm inside, wall β left at 0.98), **RT60 8 s**, Early/Late **full early**, Output **+12 dB**:

| Layout | Peak |
| --- | ---: |
| Stereo | +18.60 dBFS |
| 9.1.6 | +14.66 dBFS |
| ITU 9.1.6 | +16.11 dBFS |
| Auro 13.1 | +13.83 dBFS |
| FOA | +20.57 dBFS |
| HOA2 | +21.05 dBFS |
| HOA3 | **+21.22 dBFS** |

`FrrDspBatch1` checks each of those within 1 dB, so a later limiter would fail the test. Separate regression ceilings (+16 dBFS on the gain-0 matrix, +28 dBFS on the output-+12 and early-only sweeps) are headroom checks, not a product limit. On this tree the gain-0 matrix peaks at **+10.12 dBFS** (HOA3, RT60 0.30 s, large room, −8 dBFS RMS). The separate output-+12 sweep peaks at **+21.37 dBFS** (HOA3, RT60 3.20 s, 2×2×2, −8). The separate early-only sweep peaks at **+9.60 dBFS**. Every −18 dBFS row on 6×4×3 m stays under 0 dBFS (loudest −1.49 dBFS).

**Default Early/Late (0.70), same hot 2×2×2 m cell.** HOA3, RT60 8 s, −8 dBFS RMS, wall β left at 0.98: Output 0 dB peaks at **+8.79 dBFS**, Output +12 dB at **+20.79 dBFS**. `FrrDspBatch2` renders that cell and requires both within 1 dB. It is not the full-early corner above. Before the knob compensation the Early/Late 0.70 cell was +13.72 dBFS and +25.72 dBFS. The pre-compensation early-only worst of +23.55 dBFS is history; after compensation on the batch 1 tree that sweep was +9.18 dBFS, and on this tree it is +9.60 dBFS.

**Setting compensation** (`wetSettingGain`) is a deterministic gain from the knobs, smoothed over 30 ms with the output-gain ramp, snapped in `prepareToPlay`. It is not a signal follower: the same settings always produce the same gain, so it does not pump, and the wet/dry ratio does not depend on input level. Measured on stereo defaults on this tree, the gated wet−dry offset stays **−1.29 LU** from about −40 LUFS through −6 LUFS (pink scales 0.0593…2.97 versus −18 dBFS RMS) and a short drum/vocal-like transient reads **−0.65 LU** at full level and at −20 dB.

Early and late are treated as uncorrelated. With mix \(m\), bus ratio \(R = E_0/L_0\) and relative powers \(e\), \(l\) (each 1 at the shipped defaults):

\[
P = (1-m)^2 R\, e + m^2 l, \qquad g = \sqrt{P_\mathrm{def}/P}
\]

\(e\) follows Size (room mean) and Scatter. \(l\) follows RT60, Size, Scatter and HF damping. Below 3.2 s the Size exponent rises from 1 to 2.26 at 0.5 s, because a cathedral late bus at 0.5 s was about 3.6 dB quieter than the product of the one-knob curves. Stacking the loud-late one-knob curves (RT60 8 s, Scatter 0, HF 0) over-predicted power, so late power is divided by \(1 + 3.98\cdot\mathrm{excess}\). Excess is the product of how far each of those three factors sits above 1, and the divisor is 1 when any of them is on its default. Stereo cathedral early power is 0.080; the other buses stay at 0.041. At the shipped defaults (RT60 3.2 s, Early/Late 0.70, Scatter 0.30, HF 0.28, room mean (6+4+3)/3) \(g = 1\), so the K-weight trim still lands near **−1 LU** versus encoded dry. LFE does not take \(g\). A ±30 dB clamp is only a divide-by-zero safety; the measured grid does not hit it.

Size anchors are the factory presets (Vocal Booth, the default 6×4×3 m room, Cathedral-ish), so they include that preset’s wall β and source/listener positions. Moving Wall Beta or a position on its own is not a separate term. ITU shares the 9.1.6 ratio. Auro has its own (2.310).

Before this gain, common settings spanned roughly **−17 to +9 LU** versus encoded dry (HOA3 Early/Late and Size, stereo RT60). The five K-weight trims and the bus ratios \(R\) were not refit. On this tree the gated grid (pink −18 dBFS RMS, steady 3–6 s) is stereo **−2.86…−0.74 LU** (default −1.29), 9.1.6 **−1.31…−0.39** (−1.05), HOA3 **−1.87…−0.64** (−0.90), ITU **−1.20…−0.35** (−0.93), Auro **−1.78…−1.00** (−1.59), FOA **−1.82…−0.72** (−0.87), HOA2 **−1.89…−0.68** (−0.89). `FrrDspBatch1` still requires the grid inside **−4.50…+2.15 LU** and HOA W-only inside **−3…+0.25 LU** (HOA3 W-only measured +0.03). That window was not widened. Compensation does not include air absorption. Stereo at knob 0 is −1.19 LU on the default room and −0.17 LU on the cathedral early corner; at knob 0.02 those cells are −1.55 LU and −2.95 LU. All four stay inside the same window.

### Sweeping echo

Cubic rooms + high β make image arrival times nearly harmonic. Sweeps and noise then “zing”. Mitigations shipped on: **6×4×3 m** geometry and **Randomize ISM** (default **On**). A/B the toggle on a noise sweep or snare in Bathroom-ish / a temporarily cubic box: Off = metallic sweep, On = the zing breaks up.

### Mac / Standalone listening checklist

Load **Lumora Veil** (Standalone or VST3/AU). Shipped defaults: Dry/Wet **100%**, Early/Late **0.70**, Scatter **0.30**, RT60 **3.20 s**, Late Width **1.20**, Randomize ISM **On**. A short snare / clap and a pink-noise sweep.

| Size | Listen for |
|------|------------|
| Vocal Booth / Iso Booth | Tight ER cluster, then a short tail — no hole at ~50 ms, no boom |
| Control Room | Short RT60 still joins; no empty notch after the early hits |
| Studio Live ★ | Default: even join, Mid-solid late (not Side-only), mild air darkening with distance |
| Bathroom-ish ★ | High β, small box — Randomize On should kill the sweep; Off to hear the zing |
| Cathedral-ish ★ | Long tail, no metallic seam at 70–80 ms, not brittle HF |
| Corridor | Flutter risk if Randomize Off; On keeps it usable |
| Fan Intimate ★ / Ellipse Court ★ / Vineyard Studio ★ | Shape vs Shoe-box: early pattern should move (approx, not optical) |

Also: drop **Wall Beta** on Studio Live — later ISM should thin out. Move source farther from listener — HF should darken, not get muddy. Late field must stay Mid-hot if you solo Mid/Side. On 9.1.6 / Auro, raise **Late Width** — the bed should open (LFE stay quiet). On FOA/HOA, Y should grow vs W. Switch Shape to **Fan / Ellipse / Horseshoe / Vineyard / L-Shape / Polygon** on the same W×D×H — early hits should change. Corridor must still match shoe-box. **L-Shape alcove:** park Lis in the main hall and A/B Src in the short arm vs the main volume — ER should change (darker / fewer slaps), not just snap to a centre clamp. Polygon: Src near the rim vs centre should move the early pattern. Ceiling **Flat vs Dome / Barrel**: dome images a bit later/weaker at Focus 0 (SEE). Raise **Ceiling Focus** (host / automation) — overhead ER or first-ceiling ITDG should move; side slaps must stay. Tail only slightly darker at the same HF 0.35 — do not expect an FDN bowl. Keep Wall β / HF at defaults so D4 + vault colour do not double-muffle.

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
3. Insert **Lumora Veil** on a stereo track (Reverb category). If an older **Full Reflection Reverb** bundle is still installed, remove that `.vst3`, `.component`, or Standalone app so the host does not list the plugin twice.  
4. AU validation: `auval -v aufx FrRv FlRf`.

### Parameters

See the Chinese table above. Defaults in `DspCommon.h`: **6×4×3 m** (Size = Studio Live ★ does not write RT60), **β = 0.98**, **order 3**, **RT60 = 3.20 s**, **Early/Late = 0.70**, **Scatter = 0.30**, **Late Width = 1.20**, **Dry/Wet = 100%** (new instances; saved sessions keep the stored value), **HF damping = 0.28**, **Modulation = 0.30**, **Randomize ISM on**. Room sliders: **W/D 2–24 m**, **H 2–14 m** (booth through 20 m+ halls). The RT60 column on a Size row is a suggestion only.

Host-automatable IDs: `wallBetaL`, `wallBetaR`, `wallBetaF`, `wallBetaB`, `wallBetaFloor`, `wallBetaCeil` (also in ROOM PLAN → Per-wall β), plus `scatter` on ROOM PLAN. Hidden/debug IDs: `airAbsorption`, `ceilingFocus`, `ceilingAim`, `fdnInject`, `binauralMonitor`, `t60Lo`/`t60Hi`, `matL…matCeil`. Size presets do **not** add a parameter ID — they write the existing room / position / `wallBeta` IDs and reset face trims to 0.98. They do not write `rt60`.

### Product vs debug controls (H)

Official ship (`FRR_LISTENING_DEBUG_UI` default **ON**, `FRR_DEV_DEBUG_UI=OFF`) shows the v4-2 D-Y1 knobs console (`PluginEditor.*`): fixed header, LED tabs, Early/Late, Scatter, centre RT60 (Ø168), a four-ring IN/OUT/ER/LATE meter, and Mix (Dry/Wet + Output). Tabs are Master, Character, Advanced, Reflections; only the lower-left and lower-centre change. Design size 1100×640, scaled in fixed steps (75/100/125/150/200 %, header `UI` button). Colours live only in `Source/UiTokens.h`. `binauralMonitor` is not on the console. Plan / Elevation (`PlanEditor.*`) stays compiled and returns with `-DFRR_LISTENING_DEBUG_UI=OFF`.

Editor screenshots in `docs/ui/` come from a headless tool: configure with `-DFRR_BUILD_UI_SNAPSHOT=ON`, build `FrrUiSnapshot`, then run `FrrUiSnapshot out.png [--scale 75] [--tab Reflections] [--signal] [--hover Scatter] [--selftest]` under an X display (Xvfb works; `--hover`/`--selftest` need a window manager). `--selftest` drives drag, Shift fine-drag, wheel and double-click reset on RT60 and checks the APVTS value. Dev debug (image counts, EDC dump, Focus metadata) is a compile flag or host automation — **not** default product chrome. Catalog: `Source/UiCatalog.h`.

| Surface | IDs (stable — do not rename) | Default UI |
|---------|------------------------------|------------|
| Knobs console | `rt60`, `dryWet`, `earlyLateMix`, `scatter`, plus the four tabs | **ON** |
| Plan / Elevation | `planShape`, `ceilingType`, `wallBetaL…Ceil` | OFF (`-DFRR_LISTENING_DEBUG_UI=OFF` brings it back) |
| Dev / host-only | `ceilingFocus`, `ceilingAim`, `fdnInject`, `binauralMonitor`, materials, `airAbsorption` | OFF |
| EDC dump | `EdcExport.h` / tests | never a product control |

Showing or hiding the editor does not change audio. Same preset + same settings → identical render checksum (DSP does not read the UI flags).

Host automation lists and the in-plugin GUI are **English-only** (`Room Width`, `ISM Order`, `Dry/Wet`, …) so VST3/AU hosts and default Mac faces do not mojibake CJK. Docs may still use the Chinese product name.

### Layout

```
CMakeLists.txt
LICENSE                 MIT (plugin sources). JUCE is GPL/commercial — binaries that link JUCE must comply with JUCE’s licence.
Source/
  DspCommon.h
  ImageSourceEngine.h/.cpp   Allen–Berkley ISM, Lagrange, lock-free tap swap
  FdnReverb.h/.cpp           16-line Jot FDN, Hadamard
  Parameters.h               APVTS layout
  RoomSizePresets.h          12 factory Size rooms (data + apply helper)
  FanWrapPresets.h           8 Fan/Wrap bounding-box Size rows
  PlanTypes.h / PlanLook.h   Shape / ceiling enums + Fan Hall craft (STRICT-ORIGINAL)
  PlanGeometry.h             Piecewise wall-image ER (Fan…Polygon) + plan clamp
  RoomPlanComponent.*        Top-down plan, S/L + W/D
  ElevationComponent.*       Ceiling glyph + H brace (right dock)
  RoomPlanPanel.*            Shape / Size / Ceiling + plan + elevation + scatter
  UiMode.h / UiCatalog.h     Product vs listening-debug vs dev-debug catalog
  SpeakerLayout.h            9.1.6 / Auro 13.1 / FOA / HOA encode, 4-speaker amplitude pan, FDN decode, HOA→stereo
  Materials.h                Per-face finish / T60(f) (Neutral = identity)
  EdcExport.h                ER / FDN / Full Schroeder EDC helpers (not product chrome)
  PluginProcessor.h/.cpp     Stereo default + 9.1.6 / Auro / FOA / HOA2 / HOA3
  PluginEditor.h/.cpp        Product Plan / Elevation / wall-β / scatter; debug flags default OFF
Tests/IsmSanityCheck.cpp     Allen–Berkley + FDN / β / air / handoff / E2 / E3 / HOA / D′ EDC / materials
```

### Licence

Plugin sources: **MIT** (see `LICENSE`).  
JUCE is **not** MIT; using `FULLREFLECTION_BUILD_PLUGIN=ON` downloads JUCE under its own GPL/commercial terms.

The console embeds **Comfortaa** (display) and **Figtree** (text), both SIL Open Font License 1.1. Source licenses: `Fonts/comfortaa/OFL.txt`, `Fonts/figtree/OFL.txt`. Derivation and the Reserved Font Name note are in `Fonts/NOTICE.txt`.

Those three files are copied into every built bundle: `Contents/Resources/Licenses/` inside the VST3 and AU, and `Licenses/` beside the Linux standalone binary (inside the macOS app bundle on Apple). `scripts/macos-build.sh` copies them again after the build. `cmake --install <build-dir>` installs the same trio under `Licenses/`.
