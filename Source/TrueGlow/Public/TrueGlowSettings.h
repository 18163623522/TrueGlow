// Copyright pengxiwei. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Misc/Attribute.h"
#include "TrueGlowTypes.h"
#include "TrueGlowSettings.generated.h"

UENUM(BlueprintType)
enum class ETrueGlowSourceMode : uint8
{
	Legacy       UMETA(DisplayName = "全屏亮部"),
	SelectedLens UMETA(DisplayName = "指定物体"),
};

UENUM(BlueprintType)
enum class ETrueGlowStencilMatch : uint8
{
	ExactId    UMETA(DisplayName = "精确 ID (==)"),
	Bitmask    UMETA(DisplayName = "位掩码 (& != 0)"),
	AnyNonZero UMETA(DisplayName = "任意非零 (!= 0)"),
};

UENUM(BlueprintType)
enum class ETrueGlowSelectFilter : uint8
{
	StrictBlockAll4 UMETA(DisplayName = "R1 2x2 块全允许（推荐）"),
	StrictErode3x3  UMETA(DisplayName = "R1b 允许掩膜 3x3 腐蚀"),
	StencilOnlyB1   UMETA(DisplayName = "B1 仅 Stencil（需遮挡物也写 CustomDepth）"),
};

UENUM()
enum class ETrueGlowShape : uint8
{
	Gaussian UMETA(DisplayName = "高斯（关）"),
	Disc     UMETA(DisplayName = "圆盘 Disc"),
	Hexagon  UMETA(DisplayName = "六边形 Hexagon"),
	Cross    UMETA(DisplayName = "十字 Cross"),
};

UENUM()
enum class ETrueGlowPreset : uint8
{
	Custom UMETA(DisplayName = "Custom 自定义"),
	WuWa   UMETA(DisplayName = "鸣潮 WuWa"),
	Neon   UMETA(DisplayName = "夜景霓虹 Neon"),
	Combat UMETA(DisplayName = "战斗能量 Combat"),
	Soft   UMETA(DisplayName = "柔和 Soft"),
};

/**
 * TrueGlow v2 全局配置。
 * 注意：故意不继承 UDeveloperSettings——插件运行时模块在 Default 相位加载，
 * 而 DeveloperSettings 模块那时尚未进入进程，硬 import 会导致 DLL 无法被 OS 加载
 * （v1 验证过的结论）。唯一 UI 入口：编辑器 Window → TrueGlow 面板（M5）。
 */
UCLASS(config = Game, defaultconfig)
class TRUEGLOW_API UTrueGlowSettings : public UObject
{
	GENERATED_BODY()

public:
	static UTrueGlowSettings* Get() { return GetMutableDefault<UTrueGlowSettings>(); }

	/** 构建渲染线程快照（游戏线程调用；CVar 正值覆盖面板值）。 */
	FTrueGlowParams BuildParams() const;

#if WITH_EDITOR
	/** 仅用于面板的按住对比。弱绑定随按钮失效，不修改配置或控制台。 */
	TAttribute<bool> PreviewBypass;

	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

	// ---------------- 总控 ----------------

	UPROPERTY(EditAnywhere, Config, Category = "常规 General", meta = (DisplayName = "总开关 Enable", ToolTip = "总开关（与 tg.Enable CVar 相与）；关闭时零渲染开销直通"))
	bool bEnabled = true;

	UPROPERTY(EditAnywhere, Config, Category = "常规 General", meta = (DisplayName = "预设 Preset", ToolTip = "仅应用泛光、光条和星芒参数，保留筛选、方向和附加效果"))
	ETrueGlowPreset Preset = ETrueGlowPreset::WuWa;

	UPROPERTY(EditAnywhere, Config, Category = "常规 General", meta = (DisplayName = "接管引擎泛光", ToolTip = "仅在 TrueGlow 生效的视图关闭原生泛光，按住对比或禁用后恢复。"))
	bool bTakeOverEngineBloom = true;

	UPROPERTY(EditAnywhere, Config, Category = "常规 General", meta = (DisplayName = "作用于场景捕获", ToolTip = "是否对 SceneCapture 渲染的视图（反射、监控画面等）生效"))
	bool bAllowSceneCapture = false;

	UPROPERTY(EditAnywhere, Config, Category = "性能 Perf", meta = (DisplayName = "自动档位 AutoTier", ToolTip = "按目标帧率自动降/升档（30帧滚动平均+迟滞）；关闭时用手动档位"))
	bool bAutoTier = false;

	UPROPERTY(EditAnywhere, Config, Category = "性能 Perf", meta = (DisplayName = "目标帧率 TargetFrameRate", EditCondition = "bAutoTier", EditConditionHides, ClampMin = "30", ClampMax = "480"))
	float TargetFrameRate = 120.0f;

	UPROPERTY(EditAnywhere, Config, Category = "性能 Perf", meta = (DisplayName = "手动档位 ManualTier", EditCondition = "!bAutoTier", EditConditionHides, ToolTip = "0=Minimal 仅泛光 1=Fast +星芒 2=Medium +光条 3=High +光斑 4=Ultra 全开6级", ClampMin = "0", ClampMax = "4", ClampType = "int"))
	int32 ManualTier = 3;

	UPROPERTY(EditAnywhere, Config, Category = "性能 Perf", meta = (DisplayName = "快速金字塔 FastPyramid", ToolTip = "开启时升采样用 4-tap 双线性 Tent、L2..L5 降采样用 5-tap Dual-Filter（大幅降低 GPU 耗时）"))
	bool bFastPyramid = true;

	// ---------------- 指定物体 Selective Glow ----------------

	UPROPERTY(EditAnywhere, Config, Category = "指定物体 Selective Glow", meta = (TrueGlowQuick, DisplayName = "辉光范围", ToolTip = "全屏亮部提取，或仅让写入指定自定义深度模板值的物体发光"))
	ETrueGlowSourceMode SourceMode = ETrueGlowSourceMode::Legacy;

	UPROPERTY(EditAnywhere, Config, Category = "指定物体 Selective Glow", meta = (TrueGlowQuick, DisplayName = "自动过滤地面反光", EditCondition = "SourceMode == ETrueGlowSourceMode::Legacy", EditConditionHides, ToolTip = "延迟渲染下减少近水平表面的光照对泛光、星芒和光条的贡献。保留场景反光和自发光，无需选物体。水平的桌面和台阶也可能被识别。"))
	bool bFilterGroundReflections = true;

	UPROPERTY(EditAnywhere, Config, Category = "指定物体 Selective Glow", meta = (TrueGlowQuick, EditConditionHides, DisplayName = "目标 Stencil ID", EditCondition = "SourceMode == ETrueGlowSourceMode::SelectedLens", ClampMin = "1", ClampMax = "255", ClampType = "int"))
	int32 SourceStencilId = 200;

	UPROPERTY(EditAnywhere, Config, Category = "指定物体 Selective Glow", meta = (DisplayName = "Stencil 匹配方式", EditCondition = "SourceMode == ETrueGlowSourceMode::SelectedLens", EditConditionHides))
	ETrueGlowStencilMatch SourceStencilMatchMode = ETrueGlowStencilMatch::ExactId;

	UPROPERTY(EditAnywhere, Config, Category = "指定物体 Selective Glow", meta = (DisplayName = "严格过滤规则 FilterMode", EditCondition = "SourceMode == ETrueGlowSourceMode::SelectedLens", EditConditionHides, ToolTip = "R1=2x2块4采样全通过；R1b=外围3x3允许掩膜腐蚀；B1=仅Stencil"))
	ETrueGlowSelectFilter SourceFilterMode = ETrueGlowSelectFilter::StrictBlockAll4;

	UPROPERTY(EditAnywhere, Config, Category = "指定物体 Selective Glow", meta = (DisplayName = "深度相等容差 DepthBias", EditCondition = "SourceMode == ETrueGlowSourceMode::SelectedLens", EditConditionHides, ToolTip = "设备 Z 容差，0.0=严格相等（R4-B2 推荐，防止近贴未授权亮板泄漏）", ClampMin = "0", ClampMax = "0.01"))
	float SourceDepthBias = 0.0f;

	UPROPERTY(EditAnywhere, Config, Category = "指定物体 Selective Glow", meta = (DisplayName = "严格校验 TAA/TSR 抖动同步", EditCondition = "SourceMode == ETrueGlowSourceMode::SelectedLens", EditConditionHides, ToolTip = "开启时若 TAA/TSR 下 r.CustomDepthTemporalAAJitter==0 则严闭零辉光，避免斜面错误熄灭/泄漏"))
	bool bRequireCustomDepthJitterMatch = true;

	// ---------------- 泛光 Bloom ----------------

	UPROPERTY(EditAnywhere, Config, Category = "泛光 Bloom", meta = (TrueGlowQuick, TrueGlowLook, DisplayName = "启用泛光"))
	bool bBloomEnabled = true;

	UPROPERTY(EditAnywhere, Config, Category = "泛光 Bloom", meta = (TrueGlowQuick, TrueGlowLook, DisplayName = "强度", ToolTip = "合成时辉光层的乘数", ClampMin = "0", ClampMax = "20"))
	float BloomIntensity = 0.55f;

	UPROPERTY(EditAnywhere, Config, Category = "泛光 Bloom", meta = (TrueGlowQuick, TrueGlowLook, DisplayName = "阈值", ToolTip = "亮度高于该值才产生辉光（软阈值）", ClampMin = "0", ClampMax = "50"))
	float BloomThreshold = 1.2f;

	UPROPERTY(EditAnywhere, Config, Category = "泛光 Bloom", meta = (TrueGlowQuick, TrueGlowLook, DisplayName = "柔和度", ToolTip = "0=硬阈值，越大过渡越柔和", ClampMin = "0", ClampMax = "5"))
	float BloomKnee = 0.65f;

	UPROPERTY(EditAnywhere, Config, Category = "泛光 Bloom", meta = (TrueGlowLook, DisplayName = "金字塔层数 Levels", ToolTip = "上限 1-6（性能档位可再压低）", ClampMin = "1", ClampMax = "6", ClampType = "int"))
	int32 BloomLevels = 6;

	UPROPERTY(EditAnywhere, Config, Category = "泛光 Bloom", meta = (DisplayName = "内层色调 InnerTint", ToolTip = "细级（亮芯侧）染色；白色=原色"))
	FLinearColor BloomInnerTint = FLinearColor(1.0f, 1.0f, 1.0f, 1.0f);

	UPROPERTY(EditAnywhere, Config, Category = "泛光 Bloom", meta = (DisplayName = "外层色调 OuterTint", ToolTip = "粗级（外晕侧）染色；默认微冷——鸣潮夜景观感"))
	FLinearColor BloomOuterTint = FLinearColor(0.85f, 0.92f, 1.08f, 1.0f);

	UPROPERTY(EditAnywhere, Config, Category = "泛光 Bloom", meta = (TrueGlowLook, DisplayName = "辉光饱和度 GlowSaturation", ToolTip = "合成时对辉光层统一饱和度；1=原样，<1 收敛、>1 更艳", ClampMin = "0", ClampMax = "4"))
	float GlowSaturation = 1.12f;

	UPROPERTY(EditAnywhere, Config, Category = "泛光 Bloom", meta = (DisplayName = "中距光晕横向拉伸", ToolTip = "仅对中距离金字塔级（L2..L3）做水平各向异性拉伸；1.0=不拉伸", ClampMin = "0.25", ClampMax = "4"))
	float MidHaloStretchX = 1.0f;

	// ---------------- 光条 Streak ----------------

	UPROPERTY(EditAnywhere, Config, Category = "光条 Streak", meta = (TrueGlowQuick, TrueGlowLook, DisplayName = "启用光条"))
	bool bStreakEnabled = true;

	UPROPERTY(EditAnywhere, Config, Category = "光条 Streak", meta = (TrueGlowQuick, DisplayName = "纵向光条", EditCondition = "bStreakEnabled", ToolTip = "关闭时为横向，开启时改为纵向。切换预设会保留方向。"))
	bool bVerticalStreak = false;

	UPROPERTY(EditAnywhere, Config, Category = "光条 Streak", meta = (TrueGlowQuick, EditCondition = "bStreakEnabled", TrueGlowLook, DisplayName = "强度", ClampMin = "0", ClampMax = "20"))
	float StreakIntensity = 0.35f;

	UPROPERTY(EditAnywhere, Config, Category = "光条 Streak", meta = (DisplayName = "光条颜色 StreakTint", ToolTip = "白色 = 保留源色；默认微蓝——鸣潮夜景观感"))
	FLinearColor StreakTint = FLinearColor(0.55f, 0.75f, 1.0f, 1.0f);

	UPROPERTY(EditAnywhere, Config, Category = "光条 Streak", meta = (TrueGlowQuick, EditCondition = "bStreakEnabled", TrueGlowLook, DisplayName = "长度", ToolTip = "像素（按 1080 高度标定，随视口缩放）", ClampMin = "4", ClampMax = "4096"))
	float StreakLength = 555.0f;

	UPROPERTY(EditAnywhere, Config, Category = "光条 Streak", meta = (TrueGlowLook, DisplayName = "光条粗细 StreakThickness", ToolTip = "垂直于光条的粗细（像素@1080）；越细越接近变形镜头光条", ClampMin = "0.25", ClampMax = "64"))
	float StreakThickness = 1.5f;

	UPROPERTY(EditAnywhere, Config, Category = "光条 Streak", meta = (TrueGlowLook, DisplayName = "阈值倍率", ToolTip = "光条阈值 = 泛光阈值 × 此倍率；只抓最亮的灯", ClampMin = "1", ClampMax = "20"))
	float StreakThresholdMul = 3.5f;

	// ---------------- 星芒 Glare ----------------

	UPROPERTY(EditAnywhere, Config, Category = "星芒 Glare", meta = (TrueGlowQuick, TrueGlowLook, DisplayName = "启用星芒"))
	bool bGlareEnabled = true;

	UPROPERTY(EditAnywhere, Config, Category = "星芒 Glare", meta = (TrueGlowQuick, EditCondition = "bGlareEnabled", TrueGlowLook, DisplayName = "强度", ClampMin = "0", ClampMax = "20"))
	float GlareIntensity = 0.26f;

	UPROPERTY(EditAnywhere, Config, Category = "星芒 Glare", meta = (TrueGlowQuick, EditCondition = "bGlareEnabled", TrueGlowLook, DisplayName = "方向数", ToolTip = "4=斜十字（默认），6=六芒…", ClampMin = "2", ClampMax = "12", ClampType = "int"))
	int32 GlareDirections = 4;

	UPROPERTY(EditAnywhere, Config, Category = "星芒 Glare", meta = (TrueGlowQuick, EditCondition = "bGlareEnabled", TrueGlowLook, DisplayName = "半径", ToolTip = "像素@1080", ClampMin = "4", ClampMax = "1024"))
	float GlareRadius = 210.0f;

	UPROPERTY(EditAnywhere, Config, Category = "星芒 Glare", meta = (TrueGlowLook, DisplayName = "阈值倍率", ToolTip = "星芒阈值 = 泛光阈值 × 此倍率；只抓最亮核", ClampMin = "1", ClampMax = "20"))
	float GlareThresholdMul = 4.5f;

	// ---------------- 镜头光斑 Flare ----------------

	UPROPERTY(EditAnywhere, Config, Category = "镜头光斑 Flare", meta = (DisplayName = "启用光斑 FlareEnabled", ToolTip = "真实光源位置驱动：幻影沿 灯→屏幕中心 光轴分布，被遮挡的灯不出光斑"))
	bool bFlareEnabled = false;

	UPROPERTY(EditAnywhere, Config, Category = "镜头光斑 Flare", meta = (EditCondition = "bFlareEnabled", EditConditionHides, DisplayName = "光斑强度 FlareIntensity", ClampMin = "0", ClampMax = "8"))
	float FlareIntensity = 0.6f;

	UPROPERTY(EditAnywhere, Config, Category = "镜头光斑 Flare", meta = (EditCondition = "bFlareEnabled", EditConditionHides, DisplayName = "幻影数量 GhostCount", ClampMin = "1", ClampMax = "8", ClampType = "int"))
	int32 GhostCount = 4;

	UPROPERTY(EditAnywhere, Config, Category = "镜头光斑 Flare", meta = (EditCondition = "bFlareEnabled", EditConditionHides, DisplayName = "幻影间距 GhostSpacing", ToolTip = "相邻幻影沿光轴的间距（0.1-1.5 屏幕比例）", ClampMin = "0.1", ClampMax = "1.5"))
	float GhostSpacing = 0.45f;

	UPROPERTY(EditAnywhere, Config, Category = "镜头光斑 Flare", meta = (EditCondition = "bFlareEnabled", EditConditionHides, DisplayName = "幻影色散 GhostDispersal", ClampMin = "0", ClampMax = "4"))
	float GhostDispersal = 0.8f;

	UPROPERTY(EditAnywhere, Config, Category = "镜头光斑 Flare", meta = (EditCondition = "bFlareEnabled", EditConditionHides, DisplayName = "光环强度 HaloIntensity", ClampMin = "0", ClampMax = "8"))
	float HaloIntensity = 0.3f;

	UPROPERTY(EditAnywhere, Config, Category = "镜头光斑 Flare", meta = (EditCondition = "bFlareEnabled", EditConditionHides, DisplayName = "光环半径 HaloRadius", ClampMin = "0.02", ClampMax = "0.6"))
	float HaloRadius = 0.12f;

	// ---------------- 高级|bokeh 形状核 ----------------

	UPROPERTY(EditAnywhere, Config, Category = "高级 Advanced|形状核 Bokeh", meta = (DisplayName = "形状类型 ShapeKind", ToolTip = "圆盘/六边形/十字 bokeh 光圈形状核"))
	ETrueGlowShape BloomShapeKind = ETrueGlowShape::Gaussian;

	UPROPERTY(EditAnywhere, Config, Category = "高级 Advanced|形状核 Bokeh", meta = (DisplayName = "形状混合 ShapeMix", ToolTip = "0 = 纯金字塔，1 = 全形状核", ClampMin = "0", ClampMax = "1"))
	float BloomShapeMix = 0.0f;

	UPROPERTY(EditAnywhere, Config, Category = "高级 Advanced|形状核 Bokeh", meta = (DisplayName = "形状半径 ShapeRadius", ToolTip = "texel/级；bokeh 圈由粗级主导", ClampMin = "1", ClampMax = "16"))
	float BloomShapeRadius = 8.0f;

	// ---------------- 高级|电影质感 ----------------

	UPROPERTY(EditAnywhere, Config, Category = "高级 Advanced|电影质感 Cinematic", meta = (DisplayName = "脏镜头强度 LensDirt", ToolTip = "程序化镜头污渍调制 泛光+光条；0=关", ClampMin = "0", ClampMax = "10"))
	float LensDirtIntensity = 0.0f;

	UPROPERTY(EditAnywhere, Config, Category = "高级 Advanced|电影质感 Cinematic", meta = (DisplayName = "电影柔光强度 FilmSoft", ToolTip = "金字塔粗级低频宽晕；0=关", ClampMin = "0", ClampMax = "8"))
	float FilmSoftIntensity = 0.0f;

	UPROPERTY(EditAnywhere, Config, Category = "高级 Advanced|电影质感 Cinematic", meta = (DisplayName = "柔光半径 FilmSoftRadius", ToolTip = "越大取越粗的金字塔级（越宽越柔）", ClampMin = "0.5", ClampMax = "20"))
	float FilmSoftRadius = 3.0f;

	UPROPERTY(EditAnywhere, Config, Category = "高级 Advanced|电影质感 Cinematic", meta = (DisplayName = "双色温渐染 DualTint", ToolTip = "亮芯偏暖、外晕偏冷；0=关", ClampMin = "0", ClampMax = "2"))
	float DualTintStrength = 0.0f;

	UPROPERTY(EditAnywhere, Config, Category = "高级 Advanced|电影质感 Cinematic", meta = (DisplayName = "镜头色散", ToolTip = "辉光径向红蓝分离彩虹边；0=关", ClampMin = "0", ClampMax = "4"))
	float ChromaticDispersion = 0.0f;

	UPROPERTY(EditAnywhere, Config, Category = "高级 Advanced|电影质感 Cinematic", meta = (DisplayName = "暖芯色 WarmCoreColor"))
	FLinearColor WarmCoreColor = FLinearColor(1.0f, 0.95f, 0.85f, 1.0f);

	UPROPERTY(EditAnywhere, Config, Category = "高级 Advanced|电影质感 Cinematic", meta = (DisplayName = "冷晕色 CoolFringeColor"))
	FLinearColor CoolFringeColor = FLinearColor(0.8f, 0.9f, 1.15f, 1.0f);

	// ---------------- 高级|GodRays ----------------

	UPROPERTY(EditAnywhere, Config, Category = "高级 Advanced|光束 GodRays", meta = (DisplayName = "启用光束 GodRays", ToolTip = "径向体积光束；光源=最亮灯或蓝图覆盖"))
	bool bGodRays = false;

	UPROPERTY(EditAnywhere, Config, Category = "高级 Advanced|光束 GodRays", meta = (DisplayName = "光束强度", EditCondition = "bGodRays", EditConditionHides, ClampMin = "0", ClampMax = "20"))
	float GodRaysIntensity = 1.0f;

	UPROPERTY(EditAnywhere, Config, Category = "高级 Advanced|光束 GodRays", meta = (DisplayName = "光束长度 GodRaysLength", EditCondition = "bGodRays", EditConditionHides, ClampMin = "0.05", ClampMax = "1"))
	float GodRaysLength = 0.9f;

	UPROPERTY(EditAnywhere, Config, Category = "高级 Advanced|光束 GodRays", meta = (DisplayName = "光束衰减 GodRaysDecay", EditCondition = "bGodRays", EditConditionHides, ClampMin = "0.8", ClampMax = "0.999"))
	float GodRaysDecay = 0.965f;

	UPROPERTY(EditAnywhere, Config, Category = "高级 Advanced|光束 GodRays", meta = (DisplayName = "光束密度 GodRaysDensity", EditCondition = "bGodRays", EditConditionHides, ClampMin = "0.3", ClampMax = "3"))
	float GodRaysDensity = 1.0f;

	// ---------------- 高级|速度线 ----------------

	UPROPERTY(EditAnywhere, Config, Category = "高级 Advanced|速度线 SpeedLines", meta = (DisplayName = "启用速度线 SpeedLines"))
	bool bSpeedLines = false;

	UPROPERTY(EditAnywhere, Config, Category = "高级 Advanced|速度线 SpeedLines", meta = (DisplayName = "速度线强度", EditCondition = "bSpeedLines", EditConditionHides, ClampMin = "0", ClampMax = "20"))
	float SpeedLinesIntensity = 0.6f;

	UPROPERTY(EditAnywhere, Config, Category = "高级 Advanced|速度线 SpeedLines", meta = (DisplayName = "速度线角度 SpeedLinesAngle", ToolTip = "度：0=水平，负=右上倾", EditCondition = "bSpeedLines", EditConditionHides, ClampMin = "-90", ClampMax = "90"))
	float SpeedLinesAngle = -20.0f;

	UPROPERTY(EditAnywhere, Config, Category = "高级 Advanced|速度线 SpeedLines", meta = (DisplayName = "速度线根数 SpeedLinesCount", ToolTip = "奇数为佳", EditCondition = "bSpeedLines", EditConditionHides, ClampMin = "1", ClampMax = "16", ClampType = "int"))
	int32 SpeedLinesCount = 5;

	UPROPERTY(EditAnywhere, Config, Category = "高级 Advanced|速度线 SpeedLines", meta = (DisplayName = "速度线间距 SpeedLinesSpacing", ToolTip = "像素@1080", EditCondition = "bSpeedLines", EditConditionHides, ClampMin = "2", ClampMax = "64"))
	float SpeedLinesSpacing = 14.0f;

	UPROPERTY(EditAnywhere, Config, Category = "高级 Advanced|速度线 SpeedLines", meta = (DisplayName = "速度线长度 SpeedLinesLength", ToolTip = "中心线长，像素@1080", EditCondition = "bSpeedLines", EditConditionHides, ClampMin = "16", ClampMax = "2000"))
	float SpeedLinesLength = 520.0f;
};
