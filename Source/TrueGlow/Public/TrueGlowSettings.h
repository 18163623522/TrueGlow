// Copyright pengxiwei. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "TrueGlowTypes.h"
#include "TrueGlowSettings.generated.h"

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
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

	// ---------------- 总控 ----------------

	UPROPERTY(EditAnywhere, Config, Category = "常规 General", meta = (DisplayName = "总开关 Enable", ToolTip = "总开关（与 tg.Enable CVar 相与）；关闭时零渲染开销直通"))
	bool bEnabled = true;

	UPROPERTY(EditAnywhere, Config, Category = "常规 General", meta = (DisplayName = "作用于场景捕获 AllowSceneCapture", ToolTip = "是否对 SceneCapture 渲染的视图（反射、监控画面等）生效"))
	bool bAllowSceneCapture = false;

	// ---------------- 泛光 Bloom ----------------

	UPROPERTY(EditAnywhere, Config, Category = "泛光 Bloom", meta = (DisplayName = "启用泛光 BloomEnabled"))
	bool bBloomEnabled = true;

	UPROPERTY(EditAnywhere, Config, Category = "泛光 Bloom", meta = (DisplayName = "泛光强度 BloomIntensity", ToolTip = "合成时辉光层的乘数", ClampMin = "0", ClampMax = "20"))
	float BloomIntensity = 1.1f;

	UPROPERTY(EditAnywhere, Config, Category = "泛光 Bloom", meta = (DisplayName = "泛光阈值 BloomThreshold", ToolTip = "亮度高于该值才产生辉光（软阈值）", ClampMin = "0", ClampMax = "50"))
	float BloomThreshold = 1.2f;

	UPROPERTY(EditAnywhere, Config, Category = "泛光 Bloom", meta = (DisplayName = "阈值软膝 BloomKnee", ToolTip = "0=硬阈值，越大过渡越柔和", ClampMin = "0", ClampMax = "5"))
	float BloomKnee = 0.5f;

	UPROPERTY(EditAnywhere, Config, Category = "泛光 Bloom", meta = (DisplayName = "金字塔层数 Levels", ToolTip = "上限 1-6（性能档位可再压低）", ClampMin = "1", ClampMax = "6", ClampType = "int"))
	int32 BloomLevels = 6;

	UPROPERTY(EditAnywhere, Config, Category = "泛光 Bloom", meta = (DisplayName = "内层色调 InnerTint", ToolTip = "细级（亮芯侧）染色；白色=原色"))
	FLinearColor BloomInnerTint = FLinearColor(1.0f, 1.0f, 1.0f, 1.0f);

	UPROPERTY(EditAnywhere, Config, Category = "泛光 Bloom", meta = (DisplayName = "外层色调 OuterTint", ToolTip = "粗级（外晕侧）染色；默认微冷——鸣潮夜景观感"))
	FLinearColor BloomOuterTint = FLinearColor(0.85f, 0.92f, 1.08f, 1.0f);

	UPROPERTY(EditAnywhere, Config, Category = "泛光 Bloom", meta = (DisplayName = "辉光饱和度 GlowSaturation", ToolTip = "合成时对辉光层统一饱和度；1=原样，<1 收敛、>1 更艳", ClampMin = "0", ClampMax = "4"))
	float GlowSaturation = 1.05f;
};
