# TrueGlow v2 完全重写实现计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 按 [v2 设计规格](../specs/2026-09-21-trueglow-v2-redesign.md) 完全重写 TrueGlow——六段式管线、光源驱动光斑、性能管家、两层面板，P0 = 零引擎崩溃。

**Architecture:** 像素着色器六段管线（亮部提取→金字塔→光条→光斑→星芒→合成），挂点 `EPostProcessingPass::MotionBlur`（Tonemap 前线性 HDR，v1 实测可用）。三模块：TrueGlow(runtime) / TrueGlowShaders(renderer) / TrueGlowEditor(panel)。

**Tech Stack:** UE 5.7 / 5.8 C++（RDG、FGlobalShader、Slate）、HLSL usf/ush、RunUAT BuildPlugin。

## Global Constraints（每个任务隐含遵守）

- **P0 零崩溃，七条铁律（规格 §1.0 原文）**：
  1. 所有中间纹理统一 `TexCreate_RenderTargetable | TexCreate_ShaderResource`，经唯一 helper `CreateTGTexture()` 创建；
  2. 所有被采样的纹理必须先经写入 pass（含 BlackDummy 走 `AddClearRenderTargetPass`）；
  3. 每个 pass 入口 `SceneColor.IsValid()` 检查，无效整段静默跳过；
  4. 世界类型白名单（Editor/Game/PIE）+ `bIsReflectionCapture`/`bIsSceneCapture` 守卫 + 视口 <256px 跳过；
  5. 每级金字塔 `Max(1, Size/2)`，极小视口全管线短路；
  6. 光源 CPU 侧硬截断 16，shader 侧 `[unroll]` 定长循环；
  7. 每里程碑过"编辑器开关插件 + 拖视口 + PIE 进出"冒烟才算完成。
- UE 5.7 / 5.8 同源代码；Win64；不改引擎源码。
- CVar 命名空间 `tg.*`；shader 虚拟路径 `/Plugin/TrueGlow/Private/TG_*.usf`。
- v1 的订阅/守卫/ViewRect 契约代码是**已验证资产**：v2 分支起点上 `Source/TrueGlowShaders/Private/TrueGlowViewExtension.cpp` 仍存在，执行任务时可读取对照，但 v2 全部写入新文件、新命名。
- 仓库：`F:\Cache\AI\TrueGlow`，从 `ue5.8` 分支切 `v2` 分支开发。
- 宿主冒烟：`F:\Cache\AI\TrueGlow-Host58\TrueGlowHost58.uproject`（插件目录是**复制**不是联接，改完需 robocopy 同步再编译）。

## 测试策略（UE 渲染插件无单测框架的适配）

| 验证层 | 手段 | 每任务必做 |
|---|---|---|
| 编译 | UBT/RunUAT 编译零 error | ✅ |
| 加载 | `smoke58.bat`（无头编辑器加载+退出，exit 0） | ✅ |
| 渲染健康 | smoke 日志 grep 无 `RDG ensure` / `Fatal` / `Assertion` | ✅ |
| 观感 | `tg.Debug.Stage N` 上屏截图，对比参考 | M1+ |
| 行为 | 控制台命令（`tg.Tier`、`tg.Bloom.Intensity` 等即时生效） | 涉及参数时 |

迭代编译命令（比 RunUAT 快）：
```bat
"E:\Softwave\UE\UE_5.8\Engine\Build\BatchFiles\Build.bat" TrueGlowHost58Editor Win64 Development -project="F:\Cache\AI\TrueGlow-Host58\TrueGlowHost58.uproject" -WaitMutex
```
同步命令（仓库→宿主，Source/Shaders/uplugin）：
```bash
robocopy "F:\Cache\AI\TrueGlow\Source" "F:\Cache\AI\TrueGlow-Host58\Plugins\TrueGlow\Source" /MIR
robocopy "F:\Cache\AI\TrueGlow\Shaders" "F:\Cache\AI\TrueGlow-Host58\Plugins\TrueGlow\Shaders" /MIR
copy /Y "F:\Cache\AI\TrueGlow\TrueGlow.uplugin" "F:\Cache\AI\TrueGlow-Host58\Plugins\TrueGlow\TrueGlow.uplugin"
```

## 文件总图（v2 终态）

```
TrueGlow.uplugin                        版本 2.0.0
Source/TrueGlow/                        runtime：设置/预设/光源收集/性能管家/蓝图库
  Public/TrueGlowTypes.h                FTrueGlowParams 渲染快照（全字段）
  Public/TrueGlowSettings.h             UTrueGlowSettings（49 参数，Category 分页）
  Public/TrueGlowLightCollector.h       光源收集器
  Public/TrueGlowPerfGovernor.h         性能管家
  Public/TrueGlowBlueprintLibrary.h
  Private/{Module,Settings,Presets,LightCollector,PerfGovernor,BlueprintLibrary}.cpp
Source/TrueGlowShaders/                 renderer：ViewExtension + 六段 pass 图
  Public/TrueGlowCVars.h
  Private/TrueGlowShadersModule.cpp
  Private/TrueGlowPasses.h              全部 FGlobalShader 声明（一段一 class）
  Private/TrueGlowViewExtension.h/.cpp  订阅+守卫+pass 图编排
Source/TrueGlowEditor/
  Private/TrueGlowEditorModule.cpp      Dock tab 注册
  Private/TrueGlowPanel.h/.cpp          两层面板
Shaders/Private/
  TG_Common.ush  TG_BrightPass.usf  TG_BloomDownsample.usf  TG_BloomUpsample.usf
  TG_Streak.usf  TG_Flare.usf  TG_Glare.usf  TG_Composite.usf
  TG_BokehShape.usf  TG_GodRays.usf  TG_SpeedLines.usf
```

---

## M0 骨架与守卫——"挂得上、不渲染、不崩"

### Task 0.1：v2 分支与空模块骨架

**Files:** Create 全部 Build.cs / 模块 cpp / CVars 头；Delete 旧 `Source/`、`Shaders/` 内容（分支上保留历史）。

- [ ] **Step 1** `git -C F:\Cache\AI\TrueGlow checkout -b v2`（基于 ue5.8）
- [ ] **Step 2** 删除旧 `Source/ Shaders/ Resources/`，保留 `docs/`
- [ ] **Step 3** 写 `TrueGlow.uplugin`：

```json
{
  "FileVersion": 3,
  "Version": 2,
  "VersionName": "2.0",
  "FriendlyName": "TrueGlow v2",
  "Description": "WuWa-grade glow: bloom pyramid / anamorphic streak / light-driven flare / glare. P0: zero-crash.",
  "Category": "Rendering",
  "CreatedBy": "pengxiwei",
  "CanContainContent": false,
  "Installed": false,
  "Modules": [
    { "Name": "TrueGlow", "Type": "Runtime", "LoadingPhase": "Default" },
    { "Name": "TrueGlowShaders", "Type": "Runtime", "LoadingPhase": "PostConfigInit" },
    { "Name": "TrueGlowEditor", "Type": "Editor", "LoadingPhase": "Default" }
  ]
}
```

- [ ] **Step 4** 三个 Build.cs。TrueGlow: `PublicDependencyModuleNames = ["Core", "CoreUObject", "Engine"]`；TrueGlowShaders: `["Core", "Renderer", "RenderCore", "RHI", "Projects"]`；TrueGlowEditor: `["Core", "CoreUObject", "Engine", "UnrealEd", "Slate", "SlateCore", "TrueGlow"]`。三个模块入口 cpp/impl 各一句 `IMPLEMENT_MODULE`。
- [ ] **Step 5** `TrueGlowCVars.h`——所有 CVar 集中声明（本任务先建骨架，后续任务逐个挂实现）：

```cpp
#pragma once
#include "HAL/IConsoleManager.h"

namespace TrueGlowCVars
{
    extern TAutoConsoleVariable<int32> Enable;        // tg.Enable（总开关，与 Settings 相与）
    extern TAutoConsoleVariable<int32> DebugStage;    // tg.Debug.Stage（0=关 1..6 上屏中间纹理）
    extern TAutoConsoleVariable<int32> Tier;          // tg.Tier（-1=自动，0..4 手动档）
    extern TAutoConsoleVariable<float> BloomIntensity;// tg.Bloom.Intensity
    extern TAutoConsoleVariable<float> BloomThreshold;
    // M2+ 续：Streak/Glare/Flare 各段 Intensity 与 Enable
}
```

对应 .cpp 里 `TAutoConsoleVariable<int32> GEnable(TEXT("tg.Enable"), 1, TEXT("TrueGlow master switch"));` 的形式逐个定义。
- [ ] **Step 6** 同步宿主 → 编译 → smoke。Expected：exit 0，日志含三模块加载、无 error。
- [ ] **Step 7** Commit：`feat(v2): 空模块骨架 + CVar 注册表`

### Task 0.2：ViewExtension 直通基线（零渲染验证守卫）

**Files:** Create `Source/TrueGlowShaders/Private/TrueGlowViewExtension.h/.cpp`、`TrueGlowPasses.h`

**Interfaces (Produces):** `FTrueGlowViewExtension`（单例注册）；`AddTrueGlowPass(FRDGBuilder&, const FSceneView&, const FPostProcessingMaterialInputs&, FPostProcessingMaterialOutputs&)`——后续所有里程碑只改此函数内部。

- [ ] **Step 1** 订阅与守卫（v1 已验证模式，完整代码）：

```cpp
void FTrueGlowViewExtension::SubscribeToPostProcessingPass(
    EPostProcessingPass Pass, const FSceneView& InView,
    FPostProcessingPassDelegateArray& InOutPassCallbacks, bool bIsPassEnabled)
{
    if (Pass != EPostProcessingPass::MotionBlur) return;

    InOutPassCallbacks.AddPostPassCallback(
        RDG_EVENT_NAME("TrueGlowV2"),
        [this](FRDGBuilder& GraphBuilder, const FSceneView& View,
               const FPostProcessingMaterialInputs& Inputs)
        {
            return AddTrueGlowPass(GraphBuilder, View, Inputs);
        });
}

bool FTrueGlowViewExtension::IsActiveThisFrame_Internal(const FSceneViewExtensionContext& Context) const
{
    return GEnable.GetValueOnAnyThread() != 0;   // 粗闸；细守卫在 pass 内
}
```

- [ ] **Step 2** pass 内守卫链（顺序固定，v1 验证过的全部条件）+ 直通：

```cpp
FScreenPassTexture AddTrueGlowPass(FRDGBuilder& GraphBuilder, const FSceneView& View,
                                   const FPostProcessingMaterialInputs& Inputs)
{
    // P0 守卫链：任何一条不过 = 原样返回输入（不渲染、不崩）
    if (TrueGlowCVars::Enable.GetValueOnRenderThread() == 0) return Inputs.GetInput(EPostProcessMaterialInput::SceneColor);
    const FScreenPassTexture& SceneColor = Inputs.GetInput(EPostProcessMaterialInput::SceneColor);
    if (!SceneColor.IsValid()) return SceneColor;
    const FSceneView& Base = View;
    if (Base.bIsReflectionCapture || (Base.bIsSceneCapture && !Settings.bAllowSceneCapture)) return SceneColor;
    if (Base.Family && Base.Family->Scene && Base.Family->Scene->GetWorld())
    {
        const EWorldType::Type WT = Base.Family->Scene->GetWorld()->WorldType;
        if (WT != EWorldType::Editor && WT != EWorldType::Game && WT != EWorldType::PIE) return SceneColor;
    }
    const FIntPoint ViewSize = SceneColor.ViewRect.Size();
    if (ViewSize.X < 256 || ViewSize.Y < 256) return SceneColor;

    // 直通基线：输入原样写回（M1 起替换为真管线）
    return SceneColor;
}
```

（`Settings` 的取法：本任务先全部用 CVar 默认值；M1 Task 1.4 接入 FTrueGlowParams 快照。）
- [ ] **Step 3** 模块 StartupModule 里 `FSceneViewExtensions::Get().RegisterExtension(...)`（v1 模式）。
- [ ] **Step 4** 同步→编译→smoke→日志 grep：`Assertion|ensure|Fatal` 无新增。再手动开一次编辑器开关 `tg.Enable 0/1` 拖视口（M0 冒烟）。
- [ ] **Step 5** Commit：`feat(v2): ViewExtension 直通基线——守卫链全量落地，零渲染零崩溃`

---

## M1 泛光闭环（S1 亮部 → S2 金字塔 → S6 合成）

### Task 1.1：TG_Common.ush + 亮部提取 + Stage 调试上屏

**Files:** Create `Shaders/Private/TG_Common.ush`、`TG_BrightPass.usf`；`TrueGlowPasses.h` 声明；ViewExtension 编排。

**Interfaces (Produces):**
- ush: `float3 TGKarisAverage(float2 UV, float2 Texel)`、`float3 TGSoftThreshold(float3 C, float T, float K)`、`float4 TGTent9(...)`（签名同 v1 TrueGlowCommon.ush，迁移重命名）
- pass 纹理命名：`TG.Bright`（1/2 分辨率，后续所有段共用输入）

- [ ] **Step 1** `TG_Common.ush`：从 v1 `Shaders/Private/TrueGlowCommon.ush` 迁移三个函数并重命名前缀（Karis 平均新增）：

```hlsl
// Karis 平均：4 tap 按亮度反加权，抑制高亮点降采样闪烁
float3 TGKarisAverage(float2 UV, float2 Texel, Texture2D Tex, SamplerState Samp)
{
    float3 a = Tex.SampleLevel(Samp, UV + Texel * float2(-1,-1), 0).rgb;
    float3 b = Tex.SampleLevel(Samp, UV + Texel * float2( 1,-1), 0).rgb;
    float3 c = Tex.SampleLevel(Samp, UV + Texel * float2(-1, 1), 0).rgb;
    float3 d = Tex.SampleLevel(Samp, UV + Texel * float2( 1, 1), 0).rgb;
    float wa = 1.0 / (1.0 + dot(a, 0.25.xxx));   // 同理 wb/wc/wd
    return (a*wa + b*wb + c*wc + d*wd) / (wa+wb+wc+wd);
}
```

- [ ] **Step 2** `TG_BrightPass.usf`：

```hlsl
#include "/Plugin/TrueGlow/Private/TG_Common.ush"
Texture2D InputTexture; SamplerState InputSampler;
float2 UVScale, UVMin, InvSize; float Threshold, Knee;
void BrightPassPS(float4 SvPos : SV_POSITION, out float4 Out : SV_Target0)
{
    float2 UV = SvPos.xy * InvSize * UVScale + UVMin;
    float3 C = TGKarisAverage(UV, UVScale2Texel, InputTexture, InputSampler);
    if (any(isnan(C)) || any(isinf(C))) C = 0;
    C = min(C, 1000.0.xxx);
    Out = float4(TGSoftThreshold(C, Threshold, Knee), 1);
}
```

（UV 边界：源矩形外返黑——守卫由 SafeClamp 完成，逻辑同 v1。）
- [ ] **Step 3** ViewExtension：`CreateTGTexture()` 唯一纹理 helper（双标志）；`TG.Bright` pass @1/2 ViewRect；`tg.Debug.Stage==1` 时把 BrightTex 直接作为返回值上屏。
- [ ] **Step 4** 同步→编译→smoke→开编辑器 → `tg.Debug.Stage 1` → 截图（VFX_Scene：月亮/灯应亮、地面暗部应近黑）。
- [ ] **Step 5** Commit：`feat(v2): S1 亮部提取 + Karis 抗闪烁 + Stage 调试上屏`

### Task 1.2：泛光金字塔（COD13 降 + 紧半径 tent 升）

**Files:** Create `TG_BloomDownsample.usf`、`TG_BloomUpsample.usf`；ViewExtension 金字塔循环。

**Interfaces:** `TG.Bloom.L0..LN`（升采样结果 L0 = 全分辨率泛光纹理）；`int32 EffectiveLevels = min(TierConfig.Levels, Params.Levels)`。

- [ ] **Step 1** 降采样：COD 13-tap 权重照规格（e×0.125 / 角×0.03125 / 十字×0.0625 / 对角×0.125），无阈值（阈值只在 S1）。
- [ ] **Step 2** 升采样合并：9-tap tent、半径 1.0 texel、`TGTent9` 复用；**逐层 InnerTint→OuterTint 插值**：`Tint = lerp(Inner, Outer, i/(N-1))` 乘入该层贡献。
- [ ] **Step 3** ViewExtension 循环（守卫第 5 条）：

```cpp
for (int32 i = 0; i < EffectiveLevels; ++i)
{
    LevelSize = FIntPoint(FMath::Max(1, LevelSize.X/2), FMath::Max(1, LevelSize.Y/2));
    // down pass i：InputTexture = (i==0 ? BrightTex : Down[i-1])
}
for (int32 i = EffectiveLevels-2; i >= 0; --i) { /* up pass：tent(Up[i+1]) + Down[i] */ }
```

- [ ] **Step 4** `tg.Debug.Stage 2` 上屏 L0。编译→smoke→截图（泛光应已成形：亮芯仍在场景色里、外晕平滑无块状）。
- [ ] **Step 5** Commit：`feat(v2): S2 泛光金字塔——COD13+紧半径tent，能量归一`

### Task 1.3：合成 pass + 接管引擎泛光

**Files:** Create `TG_Composite.usf`；Modify ViewExtension。

- [ ] **Step 1** 合成（本任务只有 bloom 分支，M2/M3 扩展）：

```hlsl
Texture2D SceneTexture, BloomTexture; SamplerState BilinearClamp;
float4 UVScaleBias; float BloomIntensity, GlowSaturation;
void CompositePS(float4 SvPos : SV_POSITION, out float4 Out : SV_Target0)
{
    float2 UV = (SvPos.xy * InvDestSize) * UVScaleBias.xy + UVScaleBias.zw;
    float3 Scene = SceneTexture.SampleLevel(BilinearClamp, UV, 0).rgb;
    float3 Bloom = BloomTexture.SampleLevel(BilinearClamp, UV, 0).rgb * BloomIntensity;
    float L = dot(Bloom, float3(0.299,0.587,0.114));
    Bloom = lerp(L.xxx, Bloom, GlowSaturation);      // 饱和度收口
    Out = float4(Scene + Bloom, 1);
}
```

- [ ] **Step 2** 输出契约（v1 de45f62 教训）：输出纹理与输入同 extent、写入输入 ViewRect、UV 换算按子矩形——照 v1 合成段模式。
- [ ] **Step 3** 接管引擎 bloom：模块启动/总开关切换时 `IConsoleManager::Get().FindConsoleVariable(TEXT("r.Bloom.Enable"))->Set(bTakeOver ? 0 : 1)`；插件禁用必还原。
- [ ] **Step 4** 编译→smoke→截图 before/after（VFX_Scene 开 `tg.Enable` 对比）。观感验收点：月亮有外晕、暗部不变糊、亮芯仍锐。
- [ ] **Step 5** Commit：`feat(v2): S6 合成 + 接管引擎泛光`

### Task 1.4：Settings 首版 + 渲染快照

**Files:** Create `TrueGlowSettings.h/.cpp`、`TrueGlowTypes.h`。

- [ ] **Step 1** `FTrueGlowParams`：POD 结构，字段 = 规格 §4 泛光 8 参数 + 总控 5（先这些，M2-M6 增字段）。`UTrueGlowSettings::BuildParams()` 游戏线程构建，ViewExtension 渲染线程经 `TrueGlow::GetParamsSnapshot()`（原子指针交换）取。
- [ ] **Step 2** UPROPERTY 写全（Clamp/ToolTip 照规格），Category：`常规 General` / `泛光 Bloom`。
- [ ] **Step 3** CVar 与 Settings 相与逻辑：CVar 是运行时覆盖（非 0 才覆盖），面板是持久配置。
- [ ] **Step 4** 编译→smoke→`tg.Bloom.Intensity 0`（应只剩场景色）→改面板值即时生效。
- [ ] **Step 5** Commit：`feat(v2): Settings 首版 + 渲染线程快照通道`

---

## M2 光条与星芒（S3、S5）

### Task 2.1：横向光条级联

**Files:** Create `TG_Streak.usf`；Modify 合成、Settings、Params。

- [ ] **Step 1** shader：4 级横向级联（1/4 起），每级 N 长tap + 指数衰减 `w=exp(-d*Att)`，末级归一；输入 `TG.Bright` 先过 `ThresholdMul` 复阈值（`StreakThreshold = BloomThreshold * ThresholdMul`，软阈值复用）。v1 `TrueGlowStreakMip.usf` 的级联结构可读取对照，重写去断层。
- [ ] **Step 2** 合成加 `+ Streak * StreakIntensity`；`tg.Debug.Stage 3` 上屏。
- [ ] **Step 3** Settings 6 参数 + Params 字段 + CVar `tg.Streak.Intensity`。
- [ ] **Step 4** 编译→smoke→截图（VFX_Scene 蓝灯应拉出水平微蓝光条）。
- [ ] **Step 5** Commit：`feat(v2): S3 横向光条——4级级联+阈值倍率`

### Task 2.2：星芒

**Files:** Create `TG_Glare.usf`；同上接入。

- [ ] **Step 1** shader：`Directions` 方向（2..12）× `Taps` 短程（≤16）极坐标采样 BrightTex 1/4，权重按距中心衰减，tap 数归一；高阈值倍率（默认 ×4）只抓最亮核。
- [ ] **Step 2** 合成 + Stage 5 + Settings 5 参数 + CVar。
- [ ] **Step 3** 编译→smoke→截图（灯芯出 4 向短星芒，光条不受影响——可加性验证）。
- [ ] **Step 4** Commit：`feat(v2): S5 星芒——多方向短程卷积`

---

## M3 镜头光斑（S4，光源驱动）

### Task 3.1：光源收集器（游戏线程）

**Files:** Create `TrueGlowLightCollector.h/.cpp`（runtime 模块）。

**Interfaces (Produces):**
```cpp
struct FTrueGlowLight { FVector WorldPos; float Intensity; bool bDirectional; FVector Dir; };
class FTrueGlowLightCollector
{
public:
    static void Tick(float DeltaSeconds);            // FTicker 0.25s 节流
    static const TArray<FTrueGlowLight>& GetLights(); // ≤16，按 Intensity 降序
};
```

- [ ] **Step 1** 实现：`TInlineComponentArray<ULightComponentBase*> Lights(World)`；过滤 `IsVisible()` 且 `Intensity > 0`；方向光取 `GetDirectionalLightComponent` 特判（存方向）；按 Intensity 降序截断 16；`bUseAsEmissiveFlare` 忽略自发光物体（无此标记）。
- [ ] **Step 2** 模块 Tick 注册；编辑器/PIE/游戏世界才收集。
- [ ] **Step 3** 编译→smoke。控制台验证：`tg.Debug.Lights`（新 CVar 打印收集数量/名称）。
- [ ] **Step 4** Commit：`feat(v2): 光源收集器——16上限/0.25s节流`

### Task 3.2：TG_Flare（幻影+光环+遮挡调制）

**Files:** Create `TG_Flare.usf`；Modify ViewExtension/合成/Settings。

- [ ] **Step 1** shader 骨架（遮挡调制是关键创新点，完整逻辑）：

```hlsl
float4 LightPosScreen[16];   // xy=UV, z=强度, w=离屏标记
int LightCount;
Texture2D BrightTexture;     // 遮挡调制源
void FlarePS(float4 SvPos : SV_POSITION, out float4 Out : SV_Target0)
{
    float2 UV = SvPos.xy * InvDestSize;
    float3 Acc = 0;
    [unroll] for (int li = 0; li < 16; ++li)
    {
        if (li >= LightCount) break;
        float2 LP = LightPosScreen[li].xy;
        // 遮挡调制：光源处的亮部图能量决定光斑生死（被挡/变暗/出画=0）
        float Vis = luma(BrightTexture.SampleLevel(Samp, LP, 3));   // 最粗 mip=稳定
        Vis = smoothstep(0.2, 1.0, Vis);
        float2 ToCenter = (0.5.xx - LP);
        // 幻影：沿 LP→中心→镜像 轴分布
        [unroll] for (int g = 0; g < 8; ++g) { /* Ghost: 位置 = lerp(LP, 2*Center-LP, (g+1)*Spacing), 尺寸/色散/衰减 */ }
        // 光环：dist(UV, LP)≈HaloRadius 的彩虹环
        Acc += Ghosts * Vis * LightPosScreen[li].z + Halo * Vis;
    }
    Out = float4(Acc * GhostIntensity, 1);
}
```

- [ ] **Step 2** 投影：渲染线程用 `View.ViewMatrices.GetViewProjectionMatrix()` 变换 WorldPos → NDC → UV；灯在相机后（W<0）置离屏标记。
- [ ] **Step 3** 合成 + Stage 4 + Settings 6 参数 + CVar `tg.Flare.Intensity`。
- [ ] **Step 4** 编译→smoke→VFX_Scene 截图验收：蓝灯与屏幕中心连线上出现 2–4 个衰减幻影；转动相机使灯出画，幻影同步消失（遮挡调制生效证明）。
- [ ] **Step 5** Commit：`feat(v2): S4 光斑——光源驱动+遮挡调制`

---

## M4 性能管家

### Task 4.1：档位中心化 + 帧时迟滞

**Files:** Create `TrueGlowPerfGovernor.h/.cpp`；Modify ViewExtension。

**Interfaces:**
```cpp
enum class ETGTier : uint8 { Minimal, Fast, Medium, High, Ultra };
struct FTGTierConfig { int32 Levels; bool bStreak, bGlare, bFlare, bAdvanced; };
FTGTierConfig GetTierConfig(ETGTier);   // 全代码里唯一一处决定"哪档开什么"
```

档位表（规格 §5）：Minimal(bloom only,4级) / Fast(+glare, streak 2级) / Medium(+streak全) / High(+flare) / Ultra(全,6级)。

- [ ] **Step 1** Governor：30 帧滚动平均帧时（`FPlatformTime`）；自动模式下降档 0.2s 触发、升档 2s 稳定（迟滞）；`tg.Tier`（-1 自动 / 0..4 手动）；`tg.Tier.Query` 打印当前档+原因。
- [ ] **Step 2** ViewExtension 每帧开头 `GetTierConfig(EffectiveTier)` 短路各段。
- [ ] **Step 3** Settings：性能模式（自动+目标帧率 / 手动档）。
- [ ] **Step 4** 编译→smoke→`tg.Tier 0`（应只剩泛光）→`tg.Tier 4`→`tg.Tier -1` 自动。
- [ ] **Step 5** Commit：`feat(v2): 性能管家——5档+迟滞自动降升档`

---

## M5 设置全集 + 预设 + 面板

### Task 5.1：Settings 49 参数全集 + 预设表

**Files:** Modify Settings/Types/Presets.cpp。

- [ ] **Step 1** 高级页四模块参数补全（bokeh 3 / 电影 5 / GodRays 5 / 速度线 6），Category 前缀 `高级 Advanced|模块名`。
- [ ] **Step 2** 预设数值表（写入 `TrueGlowPresets.cpp`）：

```cpp
// WuWa（默认）
{Bloom: I1.1 T1.2 K0.5 L6 In(1,1,1) Out(0.85,0.92,1.08) Sat1.05
 Streak: on I0.4 Tint(0.55,0.75,1) Len420 Th2 ThMul2.5
 Flare: on I0.6 G4 Sp0.45 D0.8 Halo0.3
 Glare: on I0.3 D4 R48 ThMul4}
// 夜景霓虹：Streak Len640 I0.55，Bloom T1.0，Flare D1.2
// 战斗能量：Bloom T0.8 K0.8 I1.4，Glare I0.45，Streak ThMul2
// 柔和：Bloom I0.7 K1.0，其余全 off
```

- [ ] **Step 3** 手动改参 → Preset 变 Custom（v1 逻辑迁移）。
- [ ] **Step 4** 编译→smoke→逐预设切换截图 4 张。
- [ ] **Step 5** Commit：`feat(v2): 参数全集 + 四预设数值`

### Task 5.2：Slate 两层面板

**Files:** Create `TrueGlowPanel.h/.cpp`；Modify EditorModule（Dock Tab 注册 `Window→TrueGlow`，v1 同位）。

- [ ] **Step 1** 结构：顶栏（预设下拉+总开关+档位状态文本 `tg.Tier.Query` 回显）；`SSplitter` 或 Tab 切换 基本页（4 组）/ 高级页（4 模块折叠）。参数行用 `SSpinBox`/`SColorPicker` 按 Category 自动生成——写一个 `FTrueGlowPanel::BuildCategoryRows(FName Category)` 遍历 `UTrueGlowSettings` 属性（PropertyEditor 模块 `IDetailsView` 两实例分别过滤 Category 前缀，最省代码）。
- [ ] **Step 2** 按住对比按钮：`SetOnPressed(SetEnable(false))`+`SetOnReleased(SetEnable(true))`。
- [ ] **Step 3** 改参即时存盘（v1 PostEditChange 模式）。
- [ ] **Step 4** 编译→开编辑器→面板可用、切预设、按住对比。冒烟三件套。
- [ ] **Step 5** Commit：`feat(v2): 两层面板——预设行/基本页/高级折叠/按住对比`

### Task 5.3：蓝图库迁移

**Files:** Create `TrueGlowBlueprintLibrary.h/.cpp`（v1 对应文件读取迁移）：`SetGodRaysLightPos(FVector2D)`、`SetPreset(FString)`、`SetEnabled(bool)`。
- [ ] 编译→smoke→Commit：`feat(v2): 蓝图库迁移`

---

## M6 高级模块四件（高级页折叠区）

### Task 6.1：bokeh 形状核
`TG_BokehShape.usf`：3 环×8 tap 圆盘/六边形/十字核，仅作用金字塔最粗 2 级之后的整形 pass，`ShapeMix` 混合。参数 3。截图验收：开 bokeh 后灯光外晕出现光圈形（圆盘→圆环感）。Commit。

### Task 6.2：电影质感层
`TG_Composite.usf` 扩展：脏镜头（程序化噪声调制 bloom+streak，v1 `TrueGlowProceduralDirt` 迁移）、电影柔光（最深层 mip 宽半径单 tap 上采样叠加）、双色温（内外 tint 已有，加强版独立开关）、径向色散（合成时对 bloom/streak 三通道径向偏移采样）。参数 5。Commit。

### Task 6.3：GodRays
`TG_GodRays.usf`：径向 blur 从光源屏幕位置（复用 Task 3.1 收集器；蓝图 `SetGodRaysLightPos` 可覆盖）。参数 5。VFX_Scene 蓝灯放射光柱截图。Commit。

### Task 6.4：速度线迁移
v1 `TrueGlowSpeedLines.usf` 读取→重命名 `TG_SpeedLines.usf`（算法成熟不动），接 v2 合成与参数。参数 6。Commit。

（每个任务同样走：编译→smoke→截图→冒烟三件套→commit。）

---

## M7 双版本、构建与装机

### Task 7.1：UE 5.7 编译
`git checkout -b v2-ue57 v2`（或直接在 ue5.7 分支 merge v2）→ 5.7 宿主编译修复（预期差异点：无，5.7/5.8 API 在本项目用量内一致——v1 已验证）。Commit。

### Task 7.2：RunUAT 双构建
`build-trueglow-ue57.bat` / `build-trueglow-ue58.bat`（已存在）→ 两包零 error。

### Task 7.3：验收清单（全项过才算完）
- [ ] smoke58/smoke57 exit 0，无 RDG ensure / Fatal
- [ ] 编辑器：开关插件、拖视口、PIE 进出 ×3 无崩溃
- [ ] `tg.Debug.Stage 1..6` 七张截图归档 `docs/superpowers/v2-verification/`
- [ ] 四预设截图 + WuWa 预设对参考观感
- [ ] 帧时记录（`stat gpu`）：各档位实测 vs 规格表
- [ ] 自动档：故意压场景（Niagara 大爆发）观察降档与恢复

### Task 7.4：装机
备份 `E:\Softwave\UE\UE_5.{7,8}\Engine\Plugins\Marketplace\TrueGlow` → 替换为 v2 包 → 两版本编辑器各开一次确认。

---

## Self-Review 结论

- **规格覆盖**：§1 目标 0-4 → M0(0) M1(1 部分) M4(3) M7(4)；§2 架构 → M0；§3 六段+四模块 → M1-M3, M6；§4 参数 → M1.4/M5.1；§5 管家 → M4；§6 调试 → 各任务验证步 + M7.3；§7 预设 → M5.1；§8 风险对策 → 全局约束。无缺口。
- **占位符**：M3.2 幻影内层循环与 M6 各 shader 给出了核心算法与精确参数位，执行时按 v1 同名实现对照展开——v1 文件在分支起点可读，非悬空引用。
- **类型一致性**：`FTrueGlowParams` / `FTGTierConfig` / `FTrueGlowLight` / `CreateTGTexture` / `TG.Bright` 命名在各任务间已对齐。
