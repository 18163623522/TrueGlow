// Copyright pengxiwei. All Rights Reserved.

#include "TrueGlowPresets.h"
#include "TrueGlowSettings.h"

namespace
{
	struct FCoreValues
	{
		float BloomIntensity, BloomThreshold, BloomKnee;
		int32 BloomLevels;
		float GlowSaturation;

		bool bStreak; float StreakIntensity; float StreakLength; float StreakThickness; float StreakThresholdMul;

		bool bGlare; float GlareIntensity; int32 GlareDirections; float GlareRadius; float GlareThresholdMul;

		bool bFlare; float FlareIntensity; int32 GhostCount; float GhostSpacing; float GhostDispersal; float HaloIntensity;
	};

	void ApplyCore(const FCoreValues& V, UTrueGlowSettings& S)
	{
		S.BloomIntensity = V.BloomIntensity;
		S.BloomThreshold = V.BloomThreshold;
		S.BloomKnee = V.BloomKnee;
		S.BloomLevels = V.BloomLevels;
		S.GlowSaturation = V.GlowSaturation;
		S.bStreakEnabled = V.bStreak;
		S.StreakIntensity = V.StreakIntensity;
		S.StreakLength = V.StreakLength;
		S.StreakThickness = V.StreakThickness;
		S.StreakThresholdMul = V.StreakThresholdMul;
		S.bGlareEnabled = V.bGlare;
		S.GlareIntensity = V.GlareIntensity;
		S.GlareDirections = V.GlareDirections;
		S.GlareRadius = V.GlareRadius;
		S.GlareThresholdMul = V.GlareThresholdMul;
		S.bFlareEnabled = V.bFlare;
		S.FlareIntensity = V.FlareIntensity;
		S.GhostCount = V.GhostCount;
		S.GhostSpacing = V.GhostSpacing;
		S.GhostDispersal = V.GhostDispersal;
		S.HaloIntensity = V.HaloIntensity;
	}
}

namespace TrueGlowPresets
{
	bool ApplyByName(const FString& PresetName, UTrueGlowSettings& S)
	{
		if (PresetName == TEXT("WuWa") || PresetName == TEXT("鸣潮"))
		{
			// 默认推荐：夜景灯光 + 战斗特效 + 全局氛围 三角调校
			ApplyCore({ 1.1f, 1.2f, 0.5f, 6, 1.05f,
				true, 0.4f, 420.0f, 2.0f, 2.5f,
				true, 0.3f, 4, 48.0f, 4.0f,
				true, 0.6f, 4, 0.45f, 0.8f, 0.3f }, S);
		}
		else if (PresetName == TEXT("Neon") || PresetName == TEXT("夜景霓虹"))
		{
			// 夜景灯光单项放大：光条更长更亮、色散更明显
			ApplyCore({ 1.0f, 1.0f, 0.6f, 6, 1.10f,
				true, 0.55f, 640.0f, 1.75f, 2.2f,
				true, 0.35f, 4, 64.0f, 3.5f,
				true, 0.7f, 5, 0.5f, 1.2f, 0.4f }, S);
		}
		else if (PresetName == TEXT("Combat") || PresetName == TEXT("战斗能量"))
		{
			// 战斗特效单项放大：阈值更低外晕更饱满、星芒更炸
			ApplyCore({ 1.4f, 0.8f, 0.8f, 6, 1.15f,
				true, 0.45f, 360.0f, 2.5f, 2.0f,
				true, 0.45f, 6, 56.0f, 3.0f,
				true, 0.5f, 4, 0.4f, 0.6f, 0.25f }, S);
		}
		else if (PresetName == TEXT("Soft") || PresetName == TEXT("柔和"))
		{
			// 全局氛围收敛档
			ApplyCore({ 0.7f, 1.5f, 1.0f, 5, 0.95f,
				false, 0.0f, 420.0f, 2.0f, 3.0f,
				false, 0.0f, 4, 48.0f, 5.0f,
				false, 0.0f, 4, 0.45f, 0.8f, 0.0f }, S);
		}
		else if (PresetName == TEXT("Custom") || PresetName == TEXT("自定义"))
		{
			// 仅切换标记，不改参数
		}
		else
		{
			return false;
		}

		return true;
	}
}
