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
	};

	void ApplyCore(const FCoreValues& V, UTrueGlowSettings& S)
	{
		S.bBloomEnabled = true;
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
	}
}

namespace TrueGlowPresets
{
	bool ApplyByName(const FString& PresetName, UTrueGlowSettings& S)
	{
		if (PresetName == TEXT("WuWa") || PresetName == TEXT("鸣潮"))
		{
			S.Preset = ETrueGlowPreset::WuWa;
			// 柔光保留特效本色，亮芯依次带出细光条和短于光条的四向星芒。
			ApplyCore({ 0.55f, 1.2f, 0.65f, 6, 1.12f,
				true, 0.35f, 555.0f, 1.5f, 3.5f,
				true, 0.26f, 4, 210.0f, 4.5f }, S);
		}
		else if (PresetName == TEXT("Neon") || PresetName == TEXT("夜景霓虹"))
		{
			S.Preset = ETrueGlowPreset::Neon;
			// 夜景灯光单项放大：光条更长更亮
			ApplyCore({ 1.0f, 1.0f, 0.6f, 6, 1.10f,
				true, 0.55f, 640.0f, 1.75f, 2.2f,
				true, 0.35f, 4, 64.0f, 3.5f }, S);
		}
		else if (PresetName == TEXT("Combat") || PresetName == TEXT("战斗能量"))
		{
			S.Preset = ETrueGlowPreset::Combat;
			// 战斗特效单项放大：阈值更低外晕更饱满、星芒更炸
			ApplyCore({ 1.4f, 0.8f, 0.8f, 6, 1.15f,
				true, 0.45f, 360.0f, 2.5f, 2.0f,
				true, 0.45f, 6, 56.0f, 3.0f }, S);
		}
		else if (PresetName == TEXT("Soft") || PresetName == TEXT("柔和"))
		{
			S.Preset = ETrueGlowPreset::Soft;
			// 全局氛围收敛档
			ApplyCore({ 0.7f, 1.5f, 1.0f, 5, 0.95f,
				false, 0.0f, 420.0f, 2.0f, 3.0f,
				false, 0.0f, 4, 48.0f, 5.0f }, S);
		}
		else if (PresetName == TEXT("Custom") || PresetName == TEXT("自定义"))
		{
			S.Preset = ETrueGlowPreset::Custom;
		}
		else
		{
			return false;
		}

		return true;
	}
}
