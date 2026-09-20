// Copyright pengxiwei. All Rights Reserved.

#include "TrueGlowSettings.h"
#include "TrueGlowCVars.h"
#include "TrueGlowLightCollector.h"

#include "HAL/IConsoleManager.h"
#include "Misc/ConfigCacheIni.h"

FTrueGlowParams UTrueGlowSettings::BuildParams() const
{
	FTrueGlowParams P;
	P.bEnabled = bEnabled;
	P.bAllowSceneCapture = bAllowSceneCapture;
	P.bBloomEnabled = bBloomEnabled;
	P.BloomIntensity = BloomIntensity;
	P.BloomThreshold = BloomThreshold;
	P.BloomKnee = BloomKnee;
	P.BloomLevels = BloomLevels;
	P.BloomInnerTint = BloomInnerTint;
	P.BloomOuterTint = BloomOuterTint;
	P.GlowSaturation = GlowSaturation;

	// CVar 运行时覆盖（负值 = 不覆盖；供控制台实时调参）
	if (TrueGlowCVars::BloomIntensityOverride() >= 0.0f) { P.BloomIntensity = TrueGlowCVars::BloomIntensityOverride(); }
	if (TrueGlowCVars::BloomThresholdOverride() >= 0.0f) { P.BloomThreshold = TrueGlowCVars::BloomThresholdOverride(); }
	if (TrueGlowCVars::BloomLevelsOverride() >= 1) { P.BloomLevels = TrueGlowCVars::BloomLevelsOverride(); }
	P.bStreakEnabled = bStreakEnabled;
	P.StreakIntensity = StreakIntensity;
	P.StreakTint = StreakTint;
	P.StreakLength = StreakLength;
	P.StreakThickness = StreakThickness;
	P.StreakThresholdMul = StreakThresholdMul;
	P.bGlareEnabled = bGlareEnabled;
	P.GlareIntensity = GlareIntensity;
	P.GlareDirections = GlareDirections;
	P.GlareRadius = GlareRadius;
	P.GlareThresholdMul = GlareThresholdMul;
	P.bFlareEnabled = bFlareEnabled;
	P.FlareIntensity = FlareIntensity;
	P.GhostCount = GhostCount;
	P.GhostSpacing = GhostSpacing;
	P.GhostDispersal = GhostDispersal;
	P.HaloIntensity = HaloIntensity;
	P.HaloRadius = HaloRadius;
	P.Lights = FTrueGlowLightCollector::Get().GetCollectedLights();
	return P;
}

#if WITH_EDITOR
void UTrueGlowSettings::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);
	if (PropertyChangedEvent.Property)
	{
		SaveConfig();
	}
}
#endif
