# TrueGlow v2 重写设计

- 日期：2026-09-21
- 状态：待用户审查
- 范围决议：完全推倒重写（架构 / 渲染管线 / 面板全部从零；旧功能能迁则迁）
- 技术路线：方案 A —— 像素着色器六段式分级管线（否决 compute 管线与后处理材质链）

## 1. 目标与非目标

### 目标

0. **零引擎崩溃（P0，优先级高于一切观感与性能目标）**：v1 移植期踩过的每类崩溃在本设计中都有结构性对策——
   - SRV 无效 fatal assert（v1 踩过：CreateFromScreenPassTexture 需 TexCreate_ShaderResource）→ 所有中间纹理统一 `RenderTargetable | ShaderResource` 双标志，由单一 helper 创建；
   - RDG "read but never written" ensure（v1 踩过）→ 所有被采样的纹理必须先经写入 pass，包括 BlackDummy 这类常量纹理走 AddClearRenderTargetPass；
   - 输入 SceneColor 无效 → 每个 pass 入口先 `IsValid()` 检查，无效即整段跳过（静默、不崩）；
   - 世界类型 / 反射捕获 / SceneCapture / 小视口 → v1 验证过的守卫全部保留；
   - 尺寸下限 → 每级金字塔 `Max(1, size/2)`，视口极小时全管线自动短路；
   - 光源数组越界 → CPU 侧硬截断 16 个，shader 侧 `[unroll]` 定长循环；
   - 每个里程碑必须过"编辑器开关插件 + 拖视口 + PIE 进出"冒烟测试才算完成。
1. **鸣潮级辉光观感**，三个调校基准（同时作为默认预设 WuWa 的调校目标）：
   - 夜景灯光：亮芯锐利不糊、光晕衰减快、横向光条拉出电影感、暗部干净
   - 战斗特效：粒子亮芯锐、外晕饱满有能量感、亮而不溢出、色彩饱和通透
   - 全局氛围：画面通透有空气感、亮部有层次、高光不过曝不死白
2. **面板减负**：基本页约 30 个参数（v1 约 90）；bokeh 形状核 / 电影质感 / GodRays / 速度线四个进阶模块收进高级页折叠区。
3. **性能**：1080p 中端卡（3060 级）全特效 1.5–2.5 ms/帧；快速档约 0.8 ms；预算自适应可把帧率钉在目标值（如 120 fps）。
4. **双版本**：UE 5.7 与 5.8，同一套源码。

### 非目标

- 不做计算着色器管线（方案 B，收益不抵复杂度）
- 不做真实光线追踪（"光追辉光"按观感目标理解，非硬件 RT）
- 不做移动端渲染路径承诺

## 2. 总体架构

- **挂点**：维持 v1 实测可用的 `EPostProcessingPass::MotionBlur`（Tonemap 之前，输入为线性 HDR SceneColor）。
- **接管引擎泛光**：插件激活时默认设 `r.Bloom.Enable 0`（避免双重泛光能量叠加），面板可关闭接管；插件总开关关闭时恢复引擎 bloom。
- **模块划分**（沿用三模块结构，内容全部重写）：
  - `TrueGlow`（runtime）：Settings / Presets / 蓝图库 / CVars
  - `TrueGlowShaders`（renderer）：ViewExtension + 六段 pass 图 + shader 声明
  - `TrueGlowEditor`：两层式面板
- **分支策略**：TrueGlow 仓库新开 `v2` 分支重写；`ue5.7` / `ue5.8` 分支与已装引擎副本保留不动，v2 完成后各自吸收。
- **shader 文件**（13 → 11，一段一文件）：
  ```
  Shaders/Private/
    TG_Common.ush          共享：软阈值/Karis/tent/噪声
    TG_BrightPass.usf      Stage1 亮部提取
    TG_BloomDownsample.usf Stage2 降采样（COD 13-tap）
    TG_BloomUpsample.usf   Stage2 升采样合并（紧半径 tent）
    TG_Streak.usf          Stage3 横向光条级联
    TG_Flare.usf           Stage4 幻影+光环（光源驱动）
    TG_Glare.usf           Stage5 星芒
    TG_Composite.usf       Stage6 合成
    TG_BokehShape.usf      高级：形状核整形
    TG_GodRays.usf         高级：径向光束
    TG_SpeedLines.usf      高级：速度线
  ```

## 3. 渲染管线（六段式）

```
SceneColor(线性HDR, MotionBlur挂点)
  │
  ├─ S1 亮部提取 ── 1/2 分辨率，Karis 平均 + 软阈值 ─→ BrightTex
  │                                        │
  ├─ S2 泛光金字塔 ─ COD13 降 ×4–6 级，紧半径 tent 升 ─→ BloomTex
  │                                        │
  ├─ S3 横向光条 ── BrightTex 1/4 起，4 级横向级联 ──→ StreakTex
  │                                        │
  ├─ S4 镜头光斑 ── 真实光源位置驱动，遮挡调制 ─────→ FlareTex
  │                                        │
  ├─ S5 星芒 ────── 1/4 分辨率，4–6 方向短程 tap ──→ GlareTex
  │                                        │
  └─ S6 合成(全屏) ─ scene + Σ(层×强度)，饱和/色散收口
```

### S1 亮部提取（BrightTex @1/2）

- 4-tap **Karis 平均**（按亮度反加权，抑制高亮点在降采样时的闪烁），NaN/Inf→0，clamp 1000。
- **Jimenez 软阈值**（Threshold / Knee），逐段能量从源头可控。
- 快速档起始分辨率降到 1/4。

### S2 泛光金字塔（BloomTex）

- 降采样：**COD 13-tap 定死**（v1 的 Box4Tap/COD13 二选一砍掉，参数做减法、质量取上限）。
- 升采样合并：**9-tap tent、紧半径（1.0 texel）**，逐层能量归一。
- 层级 4–6：面板 Levels 参数是**上限**，性能档位实际生效层级取 `min(档位层级, Levels)`。
- **双色温渐层**：InnerTint → OuterTint 沿金字塔层级插值（替代 v1 的逐级色调数组）。
- **明确不做**：每级额外 H/V 高斯迭代、默认路径的形状核 pass——这是 v1"糊"的根源；金字塔一次成型，亮芯靠阈值曲线与紧半径保持锐利。

### S3 横向光条（StreakTex @1/4）

- 4 级横向 mip 级联（每级横向长 tap + 指数衰减，能量归一），无断层。
- 阈值模型：`StreakThreshold = BloomThreshold × ThresholdMul`（倍率替代 v1 的独立阈值开关）。
- 默认微蓝光谱染色（鸣潮夜景观感）。

### S4 镜头光斑（FlareTex）——"乱"的根治

- **光源驱动**：游戏线程收集场景光源（Point/Spot/Rect/方向光），投影到屏幕空间，取最亮 16 个经 uniform 数组传入 shader；光源列表 0.25s 刷新缓存，每帧只做投影。
- **遮挡调制**：光斑能量 × BrightTex 在该光源 UV 处的亮度——被遮挡、变暗、出画的光源不产生光斑。
- **幻影**：N 个沿"光源 → 屏幕中心"轴镜像分布，逐个尺寸衰减与色散；**光环**：光源处的彩虹环。离轴角越大概率越低。
- 自发光物体（如月亮 Niagara）不驱动光斑，由泛光+光条表现——与鸣潮一致。

### S5 星芒（GlareTex @1/4）

- 4–6 方向短程 tap 星形卷积，能量按 tap 数归一，只抓最亮核（高阈值倍率）。

### S6 合成（全屏）

- `out = scene + bloom·I₁ + streak·I₂ + flare·I₃ + glare·I₄`
- **可加性约束**：任一段启用/关闭不得改变其余段的观感（逐段调校的前提）。
- GlowSaturation：辉光层统一饱和度；径向色散只作用于辉光层，不碰场景色。

### 高级模块（高级页折叠区）

| 模块 | 内容 | 与主管线的接口 |
|---|---|---|
| bokeh 形状核 | 圆盘/六边形/十字整形 pass，仅作用于金字塔最粗 2 级 | ShapeMix 混入 BloomTex |
| 电影质感 | 程序化脏镜头（调制辉光层）、电影柔光（最深层低频宽晕）、双色温染色、径向色散 | S6 合成时混合 |
| GodRays | 径向体积光束，复用 S4 的光源屏幕位置（含蓝图驱动覆盖） | S6 合成时叠加 |
| 速度线 | 迁移 v1：任意角度 N 条平行细线 | S6 合成时叠加 |

## 4. 参数体系（基本页 ≈ 30）

| 分组 | 参数 |
|---|---|
| 总控(5) | Enable / Preset / 接管引擎泛光 / 性能模式(Auto+目标帧率 或 手动档位) / 允许SceneCapture |
| 泛光(8) | Enable / Intensity / Threshold / Knee / Levels / InnerTint / OuterTint / GlowSaturation |
| 横向光条(6) | Enable / Intensity / Tint / Length / Thickness / ThresholdMul |
| 镜头光斑(6) | Enable / Intensity / GhostCount / GhostSpacing / GhostDispersal / HaloIntensity |
| 星芒(5) | Enable / Intensity / Directions / Radius / ThresholdMul |

高级页四模块各 3–6 参数（bokeh 3 / 电影质感 5 / GodRays 5 / 速度线 6），合计 19；全局 49，但基本页只见 30。

CVars 保持 `tg.*` 命名空间（`tg.Enable`、`tg.Bloom.Intensity`、…），每段独立开关。

## 5. 性能管家（预算自适应）

| 档位 | 内容 | 1080p 中端卡估算 |
|---|---|---|
| Minimal | 仅泛光，4 级，1/2 分辨率 | ~0.5 ms |
| Fast | + 星芒，光条降 2 级 | ~0.8 ms |
| Medium | + 光条全级联 | ~1.2 ms |
| High | + 光斑（4 幻影） | ~1.8 ms |
| Ultra | 全特性，6 级 | ~2.3 ms |

- 自动模式：30 帧滚动平均帧时 vs 预算（目标帧率换算）；降档 0.2 s 内触发，升档需连续 2 s 稳定（迟滞防抖动）。面板实时显示当前档位与原因。
- 默认：手动 + High 档（自动为可选项）。
- 视口守卫（v1 已验证）全部保留：视口 <256px 跳过、SceneCapture 默认跳过、世界类型白名单（Editor/Game/PIE）。

## 6. 调试与验证

- **`tg.Debug.Stage N`**：把中间纹理直接上屏（1=亮部图、2=金字塔、3=光条、4=光斑、5=星芒、6=合成前辉光和）——远程协作逐段截图对比的核心工具。
- 验收流程：5.7/5.8 编译通过 → VFX_Scene 冒烟（无 RDG ensure、无崩溃）→ 逐段截图评审 → 预设对参考观感 → 帧时记录对照第 5 节表格。
- A/B 对比：面板"按住临时关闭"按钮（编辑器即时对比）。

## 7. 预设

| 预设 | 基准 |
|---|---|
| WuWa（默认） | 夜景灯光 + 战斗特效 + 全局氛围三角 |
| 夜景霓虹 | 夜景灯光单项放大（光条更长、色散更明显） |
| 战斗能量 | 战斗特效单项放大（阈值更低、外晕更饱满） |
| 柔和 | 全局氛围收敛档 |
| 自定义 | 手动改任何参数自动落入 |

各预设具体数值在实现计划阶段标定。

## 8. 风险与对策

| 风险 | 对策 |
|---|---|
| 编辑器多视口各自跑管线拖帧率 | 视口守卫已有；性能管家按视口计 |
| 光源收集 API 在 5.7/5.8 有差异 | 只用游戏线程 ULevel 组件遍历 + 投影，不碰渲染器内部结构 |
| 接管引擎 bloom 与项目 PPV 设置冲突 | 面板明示；关闭接管即恢复引擎行为 |
| 观感调校来回成本 | tg.Debug.Stage + 每段 CVar 独立开关 + 按住对比，把调校拆成逐段可验证 |
