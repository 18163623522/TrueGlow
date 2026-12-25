# TrueGlow 2.3.0 · UE 5.7 / Win64

## 安装

关闭编辑器。将解压后的 `TrueGlow` 文件夹放进项目的 `Plugins` 目录，确认路径为 `Plugins/TrueGlow/TrueGlow.uplugin`。同一项目只加载一份 TrueGlow。重新打开项目，启用插件后从「窗口 → TrueGlow」打开面板，打开视口实时渲染。

使用源码仓库时先随项目编译，预编译包则已包含 UE 5.7.4 Win64 编辑器模块。游戏打包时由项目编译运行时模块。更换引擎构建版本后，如提示模块不兼容，可通过项目重新编译。插件仍为 Beta。

## 开始调光

- **日常使用**　新项目默认选用“鸣潮 WuWa”，同时显示柔光、光条和星芒。升级后沿用已保存的参数，需要新版数值时可在控制台执行 `tg.ApplyPreset WuWa`。选“柔和 Soft”可以单看泛光。
- **泛光**　阈值决定哪些区域发光，强度控制明暗，柔和度控制阈值附近的过渡。调高阈值可以减少暗部起雾。
- **光条**　默认横向。勾选“纵向光条”切换方向。长度控制拖出的距离，高级页的粗细控制垂直于光条的扩散。切换预设保留方向。
- **星芒**　用方向数和半径调整亮点周围的衍射。画质档位会限制通道，星芒需 Fast 或以上，光条需 Medium 或以上。
- **指定物体**　将“辉光范围”改为“指定物体”。在项目设置里启用带模板的自定义深度通道，在目标组件上开启“渲染自定义深度通道”，把模板值设成面板里的 ID（默认 200）。面板的“本次启用”仅修改当前会话。没有匹配物体时不会退回全屏辉光。

## 自动过滤地面反光

常用页的全屏模式默认打开“自动过滤地面反光”。它对所有参与 TrueGlow 的场景视图生效，无需选择地板、设置模板或修改材质。地面仍然能看到灯光高光，插件会从泛光、光条和星芒的输入中扣除这部分光照。对比过滤效果时只切换这项，保持“接管引擎泛光”开启。

过滤使用桌面延迟渲染的深度、光照前后颜色和独立半透明层。接近水平的桌面、台阶和明亮的漫反射也可能被识别。已合并的半透明、折射、运动模糊和时域重建只能近似分离，极端重叠时可能出现残光或亮度损失。指定物体模式、前向渲染、MSAA 和无法取得所需缓冲的视图会跳过这一步。其他插件、原生泛光和材质自身画出的光晕仍由各自控制。

## 2.3 的光效变化

泛光通过最亮通道统一计算软阈值，减轻亮度变化引起的偏色。光条和星芒从各自的亮芯起算，调高对应阈值倍率，可让细小火花只保留柔光。光条从中心向两端渐隐。星芒的半径按 1080 像素画面高度标定，默认四向斜十字，支持 2 到 12 个方向。预设为原创调校。

单独检查时可用 `tg.Debug.Stage 2` 看泛光、`3` 看光条、`5` 看星芒、`6` 看合成辉光。执行 `tg.Debug.Stage 0` 恢复正常画面。

## 预设与高级设置

鸣潮、夜景霓虹、战斗能量、柔和只调整泛光、光条与星芒的预设参数。选择“自定义”保留现有数值。修改预设管理的参数会自动显示为自定义。更换筛选对象、画质和附加效果不改变预设名称。

高级页提供颜色、层数、性能、筛选规则及附加效果。新项目默认关闭光斑、光束和速度线。沿用旧项目时会保留已存设置，包括先前启用的光斑。需要纯泛光时可在高级页检查这些开关。关闭光斑和光束可跳过插件的场景灯光扫描。纵向光条与速度线同时开启时，速度线会单独使用横向采样。

“接管引擎泛光”默认开启，只对 TrueGlow 处理的视图生效。关闭该项可以叠加 UE 原生泛光。若指定物体以外仍有泛光，请检查此项和其他后处理效果。

控制台可使用 `tg.Status` 查看状态，`tg.ApplyPreset Soft` 应用预设，`tg.Enable 0` 暂停插件，`tg.Enable 1` 恢复。控制台的参数覆盖优先于面板。


<details>
<summary>旧版本设计与历史记录（含早期 UE 4.26 功能，当前操作以上文为准）</summary>

# TrueGlow

**UE 5.7/5.8 物理辉光插件**（`ue5.7` / `ue5.8` 分支；4.26 历史版本见 `main`）—— HDR 金字塔 Bloom + 变形镜头 Streak + 星芒 Glare，纯插件实现、不改引擎源码。

对标 Fab 的 REAL BLOOM；默认预设按**鸣潮**式辉光观感标定：宽半径高能量光晕、高亮点横向冰蓝光条、克制的点状星芒。效果直接在**编辑器视口**实时可见，无需 PIE。

> 📖 深入了解设计决策、每个 pass 的数学、4.26 插件开发七坑 → **[docs/TechnicalDoc.md](docs/TechnicalDoc.md)**

## 效果构成

| 通道 | 视觉 | 核心算法 |
|---|---|---|
| **Bloom** | 夜景霓虹/天空高亮整片呼吸感光晕，能量大不糊 | 软膝阈值 bright pass → 6 级金字塔（逐级高斯+染色）→ 9-tap tent 升采样合并 |
| **Streak（横向）** | 技能/武器高光拖出的横向冷蓝光条 | ¼ 分辨率 exp 衰减横向模糊迭代 + 纵向加粗，长度/粗细/衰减/次数可调 |
| **Streak（纵向）** | 灯管/霓虹上下漏光 | 独立开关与长度/强度的纵向衰减模糊组（衰减/色调/迭代与横向共用） |
| **Glare** | 点光源的短十字衍射星芒 | 4/6 方向 × 双半径采样，(1-t)² 权重 |

三通道独立开关、独立参数，在 **tonemap 之前的 HDR 线性段**合成（这就是"光追截图式"辉光
能量感的来源——物理正确的镜头眩光，而不是往屏幕上糊一层雾）。

## 快速开始

### 安装

1. 本目录（或其 junction/复制）放到目标工程 `Plugins/TrueGlow`
2. `.uproject` 启用：`"Plugins": [{ "Name": "TrueGlow", "Enabled": true }]`
3. 编译（UE 5.7，标准 BuildPlugin 流程，无需源码版引擎）：
   ```bat
   <Engine>\Engine\Build\BatchFiles\RunUAT.bat BuildPlugin ^
     -Plugin="<本插件路径>\TrueGlow.uplugin" ^
     -Package="<输出目录>" -TargetPlatforms=Win64
   ```
   把输出目录（含 Binaries）放进工程 `Plugins/TrueGlow` 即可直接用；游戏打包时从 Source 重新编译。
   也可直接把本仓库放进 `Plugins/TrueGlow` 由工程一起编译（`.uplugin` 已声明 `EngineVersion 5.7.0`）。

### 使用

| 操作 | 方式 |
|---|---|
| 调参 | **Window → TrueGlow** 面板窗口（唯一 UI 入口：预设按钮 + 全参数实时预览） |
| 预设 | 设置页 Preset 下拉：**鸣潮 WuWa**（默认）/ Neon 赛博 / Subtle 克制 / **能量蓝 EnergyBlue** / **弹道红 BallisticRed**（含速度线）/ **红日 RedSun**（8 级宽雾+光束）/ **科技蓝 TechBlue**（光束+星芒镜）；或控制台 `tg.ApplyPreset Neon` |
| 开关对比 | `tg.Enable 0` / `1`（0 = 完全旁路零开销） |
| 关引擎 bloom | 控制台 `tg.SetupVolume`（防双重辉光，建议进关卡先跑一次） |
| 实时微调 | `tg.Bloom.Intensity`、`tg.Bloom.Threshold`、`tg.Bloom.Levels`、`tg.Streak.Intensity`、`tg.Streak.Length`、`tg.Glare.Intensity`（负值=不覆盖设置页） |

编辑器视口需开 **Realtime** 实时渲染即可见；PIE 与打包游戏同样生效。

**Bloom 细节控制**（对标 REAL BLOOM）：`亮部增益`（过阈值能量增益）、`模糊核缩放 XY`
（各向异性，做椭圆/竖向光雾）、`快速模式`（跳过每级模糊保帧率）。

**光条进阶**：`使用独立阈值`（光条只抓最亮的灯，不与泛光阈值共用——霓虹场景利器）、
**双线横光 DualLine**（主横光上下各一道平行细光，双线变形镜头光斑）、光条宽度最细 0.25px。
颜色采用**保亮度染色**（白色=保留源色，彩色只改色相不改能量，星芒同）。

> 长光条断层根治：光条主 pass 改为 **Mip 级联 + 几何 tap**（远距离采样走降采样级，任意长度致密连续）。
> 参数范围已全面放宽（金字塔层数 1-8、强度类至 20、长度至 4096 等），UI 滑条与内部限制同步。

**镜头光斑 Flare**（参考 AE Optical Flares / Knoll Light Factory / HDRP）：
**幻影 Ghost**（光轴镜像光斑链+彩虹色散）、**光环 Halo**、**星芒镜 StarFilter**
（电影星芒镜式多条任意角度长芒，Mip 级联无断层）、**多边形光圈 PolyIris**（光圈叶片形状
光斑，光谱染色）、**光谱扇 ChromaFan**（彩虹扇形光束）——全部独立开关与参数。

**光束 GodRays**：屏幕空间径向体积光（Trapcode Shine 式放射光柱）——48 步迭代采样 +
指数衰减 + 交错梯度噪声去条带；**光源屏幕位置可由蓝图实时驱动**（`SetGodRaysLightPosition`，
按太阳投影/角色位置更新），另有强度/长度/衰减/密度/颜色。

**卷积核形状 KernelShape**（v0.8）：泛光每级模糊支持形状核卷积——**高斯**（默认分离卷积）、
**圆盘 Disc**（bokeh 虚化圈）、**六边形 Hexagon**（光圈形状）、**十字 Cross**。3 环×8 tap
圆环采样 + 形状距离场加权，与高斯结果按 `形状混合 ShapeMix` 混合；粗级（低分辨率）等效
屏幕半径逐级翻倍，bokeh 大圈由粗级主导。蓝图可切（`SetBloomKernelShape`）。

**速度线 SpeedLines**（v0.8）：围绕高亮源、沿**任意角度**的 N 条平行细光（弹道/速度线感，
AE 运动模糊速度线同款形态）。中心线最长最亮，向外逐条变短变淡；角度/根数/间距/长度/
粗细/颜色全参数，蓝图全套 `SetSpeedLines*`。单 pass ¼ 分辨率，Mip 级联采样无断层；
方向在像素空间构造，任意视口宽高比下角度不扭斜。金字塔层数上限同步放宽到 **8 级**。

**电影质感 Cinematic 套件**（各自独立开关）：
| 效果 | 说明 |
|---|---|
| 镜头色散 ChromaticDispersion | 辉光径向红蓝分离出彩虹边（镜头折射色散） |
| 脏镜头光晕 LensDirt | 程序化镜头污渍调制整体辉光（横向涂抹感） |
| 电影柔光层 FilmSoft | 宽半径低频能量清洗（胶片/梦境感） |
| 双色温渐染 DualTint | 亮芯偏暖、外晕偏冷（胶片色温分离） |

高斯感增强：每级模糊半径上限 8 + `高斯柔化迭代`（1-2 次 H/V 迭代，2≈真实高斯）。
`stat gpu` 里四组命名统计（Bloom/Streak/Glare/Composite）可直接看各通道耗时。

**全中文界面**：面板内全部参数与分类均中文显示。

**蓝图驱动**：`UTrueGlowBlueprintLibrary`（SetEnabled / SetBloomIntensity / SetStreakLength /
ApplyPreset / SetupEngineBloomOffVolume / SaveSettings 等静态函数），过场、游戏状态、
昼夜循环可在运行时动态调辉光，即时生效、不自动写盘。

## 架构一图流

```
SceneColor(HDR, TAA后) ─► BrightPass(软阈值,½res)
                           ├─► 金字塔L1..L6 ─► Tent升采样合并 ─┐
                           └─► ¼res基底 ─► Streak迭代 ─► Glare ─┤
SceneColor ─────────────────────────────────────────────────────┴─► 全分辨率合成 ─► tonemap 继续
```

注入点：`SceneViewExtension::SubscribeToPostProcessingPass(MotionBlur)` 的 after-pass 回调
（无条件执行、TAA 后曝光前 HDR 线性段）——REAL BLOOM 在 UE5 用 RDG 注入点做同样的事，
本插件证明了 4.26 上的等价路径。详见[技术文档 §2](docs/TechnicalDoc.md#2-渲染注入点分析)。

三模块加载相位（shader 声明必须 PostConfigInit、UCLASS 必须 Default，引擎双硬约束）：
`TrueGlowShaders`（PostConfigInit）/ `TrueGlow`（Default）/ `TrueGlowEditor`（PostEngineInit）。

## 性能

1080p 全开约 **0.5~1.5ms**（D3D11 SM5 像素着色器路线，无 compute 依赖）。降档：
金字塔级数、每级模糊、streak 迭代数、glare tap 数全部可调；`tg.Enable 0` 后仅剩一次布尔判断。

## 约束与兼容

- **Win64 + 源码版 UE 4.26.2**（Renderer 私有头 ABI 绑定，换引擎需回归验证）
- 辉光在直方图曝光之前合成，大幅增强会轻微影响自动曝光（物理合理，可用 ExposureBias 补偿）
- SceneCapture/缩略图默认不生效，`bAllowSceneCapture` 可放开

## 仓库结构

```
Source/TrueGlowShaders/   # 7 个全局 shader + 视图扩展 + RDG 管线 + CVar
Source/TrueGlow/          # 设置(UCLASS config) + 三预设 + tg.* 命令 + 蓝图函数库
Source/TrueGlowEditor/    # Window→TrueGlow 参数面板窗口（唯一 UI 入口）
Shaders/Private/           # 7 个 .usf + 公共函数库 .ush
docs/TechnicalDoc.md       # 深度技术文档（注入点证据链/三模块约束/pass 数学/七坑清单）
```

## v2.1.0 更新（R4-B2 严格筛源 + R4-B3 GPU 预算优化）

### 1. R4-B2 严格筛源（`SelectedLens` 模式）
- **双模式架构**：默认保持 `Legacy` 全屏亮部提取不变；切换至 `SelectedLens`（`tg.Source.Mode 1`）后，仅对启用 `bRenderCustomDepth` 且匹配目标 `CustomStencil` 的授权表面提取辉光。
- **严格过滤规则（`TG_BrightSelected.usf`）**：
  - `R1 StrictBlockAll4`（默认）：1/2 分辨率输出块内 2×2 共 4 个全分辨率采样必须**全部**通过 Stencil 与设备 Z 相等检查（默认 `DepthBias = 0.0`），仅在整块获准时才点加载 `SceneColor`（杜绝跨轮廓块均值与双线性串色导致的近贴未授权亮板/前景遮挡泄漏）。
  - `R1b StrictErode3x3`：在 R1 基础上对外围 3×3 允许掩膜（同时校验 Stencil 与深度可见性）做腐蚀。
  - `B1 StencilOnly`：仅校验 Stencil（适用于所有遮挡物也写入 CustomDepth 的场景）。
- **严闭零辉光保护**：`SelectedLens` 模式下若 `r.CustomDepth != 3`、CustomDepth 纹理无效或 TAA/TSR 开启时 `r.CustomDepthTemporalAAJitter == 0`（可通过 `tg.Source.RequireJitterMatch 0` 关闭），管线立即严闭并输出零辉光，绝不回退全屏。
- **诊断与蓝图接口**：
  - `tg.Debug.Stage 6/7/8`：分别输出 `CombinedGlow`、`SourceMask`（R=块允许 / G=Stencil / B=深度可见）与最近邻放大的 `SelectedBright`。
  - `tg.Status`：控制台打印当前筛源模式、性能档位与 `r.CustomDepth` 就绪状态。
  - `UTrueGlowBlueprintLibrary::SetPrimitiveTrueGlowTag(Component, bEnable, StencilId)`：一键为图元打标/取消 `CustomDepth + CustomStencil`。

### 2. R4-B3 GPU 预算优化
- **4-tap 硬件双线性 Tent 升采样**（`TG_FAST_UPSAMPLE`，`TGTent4`）与 **L2..L5 5-tap Dual-Filter 降采样**（`TG_FAST_DOWNSAMPLE`），由 `bFastPyramid` / `tg.Perf.FastPyramid` 控制（L1 保留 13-tap COD 抗闪烁）。
- **合成 Pass 编译期特化（`FTGCompositePS`）**：按需编译 `TG_USE_AUX_CHANNELS`、`TG_USE_CINEMATIC_FX`、`TG_USE_DEBUG_VIEW` 排列（纯 Bloom 路径仅 2 次纹理采样），并修复色散绿通道误读。
- **零额外清除与纹理复用**：以 `GSystemTextures.GetBlackDummy` 替代每帧 `TG.Black` 清除 Pass，复用金字塔 `L1` 作为 `QuarterTex`，并在 `Inputs.OverrideOutput` 有效时直接复用目标。
- **Stencil 优先波前早退**：`TG_BrightSelected.usf` 在读取 `SceneDepth`/`CustomDepth`/`SceneColor` 前先检查 2×2 Stencil，跳过 95%+ 非目标背景像素。

### 3. 新增 CVar 一览
- `tg.Source.Mode`（`0`=Legacy, `1`=SelectedLens）、`tg.Source.StencilId`（`1..255`）、`tg.Source.MatchMode`（`0`=ExactId, `1`=Bitmask, `2`=AnyNonZero）
- `tg.Source.Filter`（`0`=R1, `1`=R1b, `2`=B1）、`tg.Source.DepthBias`（默认 `0.0`）、`tg.Source.RequireJitterMatch`
- `tg.Perf.FastPyramid`、`tg.Bloom.MidStretchX`、`tg.Status`

### 4. UE 5.7.4 验证摘要
- `Build.bat`（`TrueGlow_Host57Editor Win64 Development`）：0 错误、0 警告。
- 真机 GPU 自动化测试（`Automation RunTests TrueGlow`）：**7/7 全部通过**（含 25/25 全局着色器排列编译与 `TrueGlow.Render.GPUPipelineSmoke` 实机渲染冒烟）。
- `RunUAT.bat BuildPlugin -TargetPlatforms=Win64 -Rocket`：独立插件包编译打包通过。

</details>

## License

MIT
