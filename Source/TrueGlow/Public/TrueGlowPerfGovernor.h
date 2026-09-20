// Copyright pengxiwei. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/** 性能档位（规格 §5）。 */
enum class ETGTier : uint8
{
	Minimal = 0,
	Fast    = 1,
	Medium  = 2,
	High    = 3,
	Ultra   = 4,
};

/** 单档位配置——全代码里唯一决定"哪档开什么"的地方。 */
struct FTGTierConfig
{
	int32 Levels = 4;        // 金字塔层级上限
	int32 StreakStages = 4;  // 光条级联数（2=快速档降级）
	bool bStreak = false;
	bool bGlare = false;
	bool bFlare = false;
};

/**
 * 性能管家：30 帧滚动平均帧时 vs 预算（目标帧率换算）；
 * 降档 0.2s 触发、升档需 2s 稳定（迟滞防抖）。
 * 手动模式（bAutoTier=false 或 tg.Tier>=0）直接生效。
 */
class TRUEGLOW_API FTrueGlowPerfGovernor
{
public:
	static FTrueGlowPerfGovernor& Get();

	/** 由主模块 Ticker 每帧驱动。 */
	static void Tick(float DeltaSeconds);

	/** 当前生效档位（含手动覆盖逻辑）。 */
	static ETGTier GetCurrentTier();

	/** 档位配置表（唯一真相源）。 */
	static FTGTierConfig GetTierConfig(ETGTier Tier);

	/** 最近一次档位变化的原因（面板/控制台显示用）。 */
	static const FString& GetLastReason();

private:
	void Update(float DeltaSeconds);

	float RecentAvgMs = 16.6f;
	float OverBudgetTime = 0.0f;
	float UnderBudgetTime = 0.0f;
	ETGTier CurrentTier = ETGTier::High;
	FString LastReason = TEXT("manual/default");
};
