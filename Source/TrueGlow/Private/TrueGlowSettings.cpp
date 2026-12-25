// Copyright pengxiwei. All Rights Reserved.

#include "TrueGlowSettings.h"
#include "TrueGlowCVars.h"
#include "TrueGlowPerfGovernor.h"
#include "TrueGlowPresets.h"
#include "TrueGlowBlueprintLibrary.h"

#include "HAL/IConsoleManager.h"
#include "Misc/ConfigCacheIni.h"

FTrueGlowParams UTrueGlowSettings::BuildParams() const
{
	FTrueGlowParams P;
	P.bEnabled = bEnabled;
#if WITH_EDITOR
	if (PreviewBypass.IsBound() && PreviewBypass.Get())
	{
		P.bEnabled = false;
	}
#endif
	P.bAllowSceneCapture = bAllowSceneCapture;
	P.bTakeOverEngineBloom = bTakeOverEngineBloom;
	P.bBloomEnabled = bBloomEnabled;
	P.BloomIntensity = BloomIntensity;
	P.BloomThreshold = BloomThreshold;
	P.BloomKnee = BloomKnee;
	P.BloomLevels = BloomLevels;
	P.BloomInnerTint = BloomInnerTint;
	P.BloomOuterTint = BloomOuterTint;
	P.GlowSaturation = GlowSaturation;
	P.MidHaloStretchX = MidHaloStretchX;
	P.bFastPyramid = bFastPyramid;

	// 严格筛源（R4-B2）
	P.SourceMode = static_cast<int32>(SourceMode);
	P.SourceStencilId = SourceStencilId;
	P.SourceStencilMatchMode = static_cast<int32>(SourceStencilMatchMode);
	P.SourceFilterMode = static_cast<int32>(SourceFilterMode);
	P.SourceDepthBias = SourceDepthBias;
	P.bRequireCustomDepthJitterMatch = bRequireCustomDepthJitterMatch;

	// CVar 运行时覆盖（负值 = 不覆盖；供控制台实时调参）
	if (TrueGlowCVars::BloomIntensityOverride() >= 0.0f) { P.BloomIntensity = TrueGlowCVars::BloomIntensityOverride(); }
	if (TrueGlowCVars::BloomThresholdOverride() >= 0.0f) { P.BloomThreshold = TrueGlowCVars::BloomThresholdOverride(); }
	if (TrueGlowCVars::BloomLevelsOverride() >= 1) { P.BloomLevels = TrueGlowCVars::BloomLevelsOverride(); }
	if (TrueGlowCVars::BloomMidStretchXOverride() > 0.0f) { P.MidHaloStretchX = TrueGlowCVars::BloomMidStretchXOverride(); }
	if (TrueGlowCVars::FastPyramidOverride() >= 0) { P.bFastPyramid = (TrueGlowCVars::FastPyramidOverride() != 0); }
	if (TrueGlowCVars::SourceModeOverride() >= 0) { P.SourceMode = FMath::Clamp(TrueGlowCVars::SourceModeOverride(), 0, 1); }
	P.bFilterGroundReflections = bFilterGroundReflections && P.SourceMode == int32(ETrueGlowSourceMode::Legacy);
	if (TrueGlowCVars::SourceStencilIdOverride() >= 0) { P.SourceStencilId = FMath::Clamp(TrueGlowCVars::SourceStencilIdOverride(), 0, 255); }
	if (TrueGlowCVars::SourceMatchModeOverride() >= 0) { P.SourceStencilMatchMode = FMath::Clamp(TrueGlowCVars::SourceMatchModeOverride(), 0, 2); }
	if (TrueGlowCVars::SourceFilterModeOverride() >= 0) { P.SourceFilterMode = FMath::Clamp(TrueGlowCVars::SourceFilterModeOverride(), 0, 2); }
	if (TrueGlowCVars::SourceDepthBiasOverride() >= 0.0f) { P.SourceDepthBias = TrueGlowCVars::SourceDepthBiasOverride(); }
	if (TrueGlowCVars::SourceRequireJitterMatchOverride() >= 0) { P.bRequireCustomDepthJitterMatch = (TrueGlowCVars::SourceRequireJitterMatchOverride() != 0); }
	P.bStreakEnabled = bStreakEnabled;
	P.bVerticalStreak = bVerticalStreak;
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

	// 性能管家：档位决定层级上限与各段实际生效（CVar tg.Tier>=0 优先于面板）
	const FTGTierConfig Tier = FTrueGlowPerfGovernor::GetTierConfig(FTrueGlowPerfGovernor::GetCurrentTier());
	P.BloomLevels = FMath::Min(P.BloomLevels, Tier.Levels);
	P.StreakStages = Tier.StreakStages;
	P.bStreakEnabled = P.bStreakEnabled && Tier.bStreak;
	P.bGlareEnabled = P.bGlareEnabled && Tier.bGlare;
	P.bFlareEnabled = P.bFlareEnabled && Tier.bFlare;
	P.BloomShapeKind = (BloomShapeKind == ETrueGlowShape::Gaussian) ? -1 : int32(BloomShapeKind) - 1;
	P.BloomShapeMix = BloomShapeMix;
	P.BloomShapeRadius = BloomShapeRadius;
	P.LensDirtIntensity = LensDirtIntensity;
	P.FilmSoftIntensity = FilmSoftIntensity;
	P.FilmSoftRadius = FilmSoftRadius;
	P.DualTintStrength = DualTintStrength;
	P.WarmCoreColor = WarmCoreColor;
	P.CoolFringeColor = CoolFringeColor;
	P.ChromaticDispersion = ChromaticDispersion;
	P.bGodRays = bGodRays;
	P.GodRaysIntensity = GodRaysIntensity;
	P.GodRaysLength = GodRaysLength;
	P.GodRaysDecay = GodRaysDecay;
	P.GodRaysDensity = GodRaysDensity;
	FVector2D BPOverride;
	if (UTrueGlowBlueprintLibrary::GetGodRaysLightPosOverride(BPOverride))
	{
		P.bGodRaysUseOverride = true;
		P.GodRaysLightPos = BPOverride;
	}
	P.bSpeedLines = bSpeedLines;
	P.SpeedLinesIntensity = SpeedLinesIntensity;
	P.SpeedLinesAngle = SpeedLinesAngle;
	P.SpeedLinesCount = SpeedLinesCount;
	P.SpeedLinesSpacing = SpeedLinesSpacing;
	P.SpeedLinesLength = SpeedLinesLength;
	return P;
}

#if WITH_EDITOR
void UTrueGlowSettings::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);

	const FName ChangedName = PropertyChangedEvent.GetMemberPropertyName();
	if (ChangedName == GET_MEMBER_NAME_CHECKED(UTrueGlowSettings, Preset))
	{
		// 预设切换：应用预设值
		const UEnum* Enum = StaticEnum<ETrueGlowPreset>();
		const FString Name = Enum ? Enum->GetNameStringByValue(int64(Preset)) : FString();
		TrueGlowPresets::ApplyByName(Name, *this);
	}
	else if (PropertyChangedEvent.MemberProperty && PropertyChangedEvent.MemberProperty->HasMetaData(TEXT("TrueGlowLook")))
	{
		Preset = ETrueGlowPreset::Custom;
	}

	if (PropertyChangedEvent.Property && !(PropertyChangedEvent.ChangeType & EPropertyChangeType::Interactive))
	{
		SaveConfig();
	}
}
#endif
