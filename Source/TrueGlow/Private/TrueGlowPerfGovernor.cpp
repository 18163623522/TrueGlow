// Copyright pengxiwei. All Rights Reserved.

#include "TrueGlowPerfGovernor.h"
#include "TrueGlowSettings.h"
#include "TrueGlowCVars.h"

#include "HAL/IConsoleManager.h"

namespace
{
	constexpr int32 RollingWindow = 30;
	float RollingSamples[RollingWindow] = {};
	int32 RollingIndex = 0;
	bool RollingValid = false;
}

FTrueGlowPerfGovernor& FTrueGlowPerfGovernor::Get()
{
	static FTrueGlowPerfGovernor Instance;
	return Instance;
}

FTGTierConfig FTrueGlowPerfGovernor::GetTierConfig(ETGTier Tier)
{
	switch (Tier)
	{
	case ETGTier::Minimal:
		return { 4, 2, false, false, false };   // 仅泛光
	case ETGTier::Fast:
		return { 4, 2, false, true, false };    // + 星芒，光条降 2 级
	case ETGTier::Medium:
		return { 5, 4, true, true, false };     // + 光条全级联
	case ETGTier::Ultra:
		return { 6, 4, true, true, true };      // 全特性 6 级
	case ETGTier::High:
	default:
		return { 5, 4, true, true, true };      // + 光斑（4 幻影）
	}
}

const FString& FTrueGlowPerfGovernor::GetLastReason()
{
	return Get().LastReason;
}

ETGTier FTrueGlowPerfGovernor::GetCurrentTier()
{
	// 手动覆盖优先：tg.Tier CVar >= 0 > 面板手动档 > 自动
	const int32 CVarTier = TrueGlowCVars::GetTierOverride();
	if (CVarTier >= 0 && CVarTier <= 4)
	{
		return static_cast<ETGTier>(CVarTier);
	}

	const UTrueGlowSettings* Settings = GetDefault<UTrueGlowSettings>();
	if (!Settings->bAutoTier)
	{
		return static_cast<ETGTier>(FMath::Clamp(Settings->ManualTier, 0, 4));
	}

	return Get().CurrentTier;
}

void FTrueGlowPerfGovernor::Tick(float DeltaSeconds)
{
	Get().Update(DeltaSeconds);
}

void FTrueGlowPerfGovernor::Update(float DeltaSeconds)
{
	const UTrueGlowSettings* Settings = GetDefault<UTrueGlowSettings>();
	if (!Settings->bAutoTier)
	{
		return;
	}

	// 滚动平均帧时（ms）
	const float SampleMs = FMath::Max(DeltaSeconds * 1000.0f, 0.1f);
	if (!RollingValid)
	{
		for (int32 i = 0; i < RollingWindow; ++i)
		{
			RollingSamples[i] = SampleMs;
		}
		RollingValid = true;
	}
	else
	{
		RollingSamples[RollingIndex] = SampleMs;
		RollingIndex = (RollingIndex + 1) % RollingWindow;
	}

	float Sum = 0.0f;
	for (int32 i = 0; i < RollingWindow; ++i)
	{
		Sum += RollingSamples[i];
	}
	RecentAvgMs = Sum / float(RollingWindow);

	const float TargetFps = FMath::Max(30.0f, Settings->TargetFrameRate);
	const float BudgetMs = 1000.0f / TargetFps;

	// 迟滞：超预算 2% 持续 0.2s → 降档；低于预算 85% 持续 2s → 升档
	if (RecentAvgMs > BudgetMs * 1.02f)
	{
		OverBudgetTime += SampleMs;
		UnderBudgetTime = 0.0f;
		if (OverBudgetTime >= 200.0f && CurrentTier > ETGTier::Minimal)
		{
			CurrentTier = static_cast<ETGTier>(int32(CurrentTier) - 1);
			LastReason = FString::Printf(TEXT("auto-down %.1fms > %.1fms budget"), RecentAvgMs, BudgetMs);
			OverBudgetTime = 0.0f;
			UnderBudgetTime = 0.0f;
		}
	}
	else if (RecentAvgMs < BudgetMs * 0.85f)
	{
		UnderBudgetTime += SampleMs;
		OverBudgetTime = 0.0f;
		if (UnderBudgetTime >= 2000.0f && CurrentTier < ETGTier::Ultra)
		{
			CurrentTier = static_cast<ETGTier>(int32(CurrentTier) + 1);
			LastReason = FString::Printf(TEXT("auto-up %.1fms < %.1fms headroom"), RecentAvgMs, BudgetMs * 0.85f);
			UnderBudgetTime = 0.0f;
			OverBudgetTime = 0.0f;
		}
	}
	else
	{
		OverBudgetTime = 0.0f;
		UnderBudgetTime = 0.0f;
	}
}

// 控制台查询：当前档位 + 原因
static FAutoConsoleCommand GTGTierQuery(
	TEXT("tg.Tier.Query"),
	TEXT("Print current TrueGlow tier and the reason for the last change."),
	FConsoleCommandDelegate::CreateLambda([]()
	{
		const ETGTier Tier = FTrueGlowPerfGovernor::GetCurrentTier();
		const TCHAR* Names[] = { TEXT("Minimal"), TEXT("Fast"), TEXT("Medium"), TEXT("High"), TEXT("Ultra") };
		UE_LOG(LogTemp, Log, TEXT("TrueGlow tier: %s (%s)"), Names[int32(Tier)], *FTrueGlowPerfGovernor::GetLastReason());
	}));
