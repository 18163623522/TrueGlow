// Copyright pengxiwei. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "TrueGlowSettings.h"
#include "TrueGlowPresets.h"
#include "TrueGlowPerfGovernor.h"
#include "TrueGlowBlueprintLibrary.h"
#include "TrueGlowSourceSelectMath.h"
#include "Components/StaticMeshComponent.h"
#include "HAL/IConsoleManager.h"

namespace
{
	struct FScopedCVarInt
	{
		IConsoleVariable* CVar = nullptr;
		int32 OldVal = 0;
		FScopedCVarInt(const TCHAR* Name, int32 NewVal)
		{
			CVar = IConsoleManager::Get().FindConsoleVariable(Name);
			if (CVar)
			{
				OldVal = CVar->GetInt();
				CVar->SetWithCurrentPriority(NewVal);
			}
		}
		~FScopedCVarInt()
		{
			if (CVar)
			{
				CVar->SetWithCurrentPriority(OldVal);
			}
		}
	};

	struct FScopedCVarFloat
	{
		IConsoleVariable* CVar = nullptr;
		float OldVal = 0.0f;
		FScopedCVarFloat(const TCHAR* Name, float NewVal)
		{
			CVar = IConsoleManager::Get().FindConsoleVariable(Name);
			if (CVar)
			{
				OldVal = CVar->GetFloat();
				CVar->SetWithCurrentPriority(NewVal);
			}
		}
		~FScopedCVarFloat()
		{
			if (CVar)
			{
				CVar->SetWithCurrentPriority(OldVal);
			}
		}
	};
}

// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTrueGlowSettingsAndCVarsTest,
	"TrueGlow.Settings.DefaultsAndCVarOverrides",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTrueGlowSettingsAndCVarsTest::RunTest(const FString& Parameters)
{
	UTrueGlowSettings* S = NewObject<UTrueGlowSettings>();
	TestNotNull(TEXT("Transient settings object created"), S);

	// Default Legacy invariance + R4-B2/B3 defaults
	TestEqual(TEXT("Default SourceMode is Legacy"), S->SourceMode, ETrueGlowSourceMode::Legacy);
	TestEqual(TEXT("Default SourceStencilId is 200"), S->SourceStencilId, 200);
	TestEqual(TEXT("Default SourceFilterMode is R1 StrictBlockAll4"), S->SourceFilterMode, ETrueGlowSelectFilter::StrictBlockAll4);
	TestEqual(TEXT("Default SourceDepthBias is 0.0"), S->SourceDepthBias, 0.0f);
	TestTrue(TEXT("Default RequireCustomDepthJitterMatch is true"), S->bRequireCustomDepthJitterMatch);
	TestTrue(TEXT("Default bFastPyramid is true"), S->bFastPyramid);
	TestEqual(TEXT("Default MidHaloStretchX is 1.0"), S->MidHaloStretchX, 1.0f);

	const FTrueGlowParams DefaultP = S->BuildParams();
	TestEqual(TEXT("Default BuildParams SourceMode"), DefaultP.SourceMode, 0);
	TestTrue(TEXT("Full screen filters floor lighting without tags"), DefaultP.bFilterGroundReflections);
	{
		TGuardValue<bool> OptOut(S->bFilterGroundReflections, false);
		TestFalse(TEXT("Full screen opt-out"), S->BuildParams().bFilterGroundReflections);
	}
	TestEqual(TEXT("Default BuildParams DepthBias"), DefaultP.SourceDepthBias, 0.0f);

	// CVar overrides
	{
		FScopedCVarInt CMode(TEXT("tg.Source.Mode"), 1);
		FScopedCVarInt CStencil(TEXT("tg.Source.StencilId"), 42);
		FScopedCVarInt CMatch(TEXT("tg.Source.MatchMode"), 1);
		FScopedCVarInt CFilter(TEXT("tg.Source.Filter"), 1);
		FScopedCVarFloat CBias(TEXT("tg.Source.DepthBias"), 0.0001f);
		FScopedCVarInt CJitter(TEXT("tg.Source.RequireJitterMatch"), 0);
		FScopedCVarInt CFast(TEXT("tg.Perf.FastPyramid"), 0);
		FScopedCVarFloat CStretch(TEXT("tg.Bloom.MidStretchX"), 1.75f);

		const FTrueGlowParams P = S->BuildParams();
		TestEqual(TEXT("CVar SourceMode override"), P.SourceMode, 1);
		TestFalse(TEXT("Do not filter an explicitly selected emitter"), P.bFilterGroundReflections);
		TestEqual(TEXT("CVar StencilId override"), P.SourceStencilId, 42);
		TestEqual(TEXT("CVar MatchMode override"), P.SourceStencilMatchMode, 1);
		TestEqual(TEXT("CVar FilterMode override"), P.SourceFilterMode, 1);
		TestTrue(TEXT("CVar DepthBias override"), FMath::IsNearlyEqual(P.SourceDepthBias, 0.0001f, 1e-6f));
		TestFalse(TEXT("CVar RequireJitterMatch override"), P.bRequireCustomDepthJitterMatch);
		TestFalse(TEXT("CVar FastPyramid override"), P.bFastPyramid);
		TestTrue(TEXT("CVar MidHaloStretchX override"), FMath::IsNearlyEqual(P.MidHaloStretchX, 1.75f, 1e-4f));
	}

	return true;
}

// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTrueGlowSourceSelectR1Test,
	"TrueGlow.SourceSelect.R1BlockRuleAndR4Cases",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTrueGlowSourceSelectR1Test::RunTest(const FString& Parameters)
{
	using namespace TrueGlowSourceSelectMath;

	auto MakeAuth = [](float Z = 0.00873f, uint32 Stencil = 200, FLinearColor Col = FLinearColor(5.0f, 5.0f, 5.0f, 1.0f))
	{
		return FTexelSample{ Stencil, Z, Z, Col };
	};
	auto MakeNearPlate = [](float SceneZ, float CustomZ, uint32 Stencil = 200, FLinearColor Col = FLinearColor(50.0f, 50.0f, 50.0f, 1.0f))
	{
		// Near unauthorized plate in front of authorized surface: CustomDepth still holds authorized face's Z & Stencil!
		return FTexelSample{ Stencil, SceneZ, CustomZ, Col };
	};

	// 1. Authorized interior 4x4 block passes R1 and R1b
	FTexelSample AuthGrid[16];
	for (int32 i = 0; i < 16; ++i) { AuthGrid[i] = MakeAuth(); }
	FLinearColor Mean = FLinearColor::Black;
	TestTrue(TEXT("Authorized interior passes R1"), EvaluateBlock4x4(AuthGrid, 200, 0, 0, 0.0f, Mean));
	TestTrue(TEXT("Authorized interior passes R1b"), EvaluateBlock4x4(AuthGrid, 200, 0, 1, 0.0f, Mean));
	TestTrue(TEXT("Authorized interior mean == 5.0"), FMath::IsNearlyEqual(Mean.R, 5.0f, 1e-4f));

	// 2. R4-B2 near plate (0.2mm gap at C2 -> diff = 5.327e-7):
	// Default tolerance 1e-6 admits plate (failure), DepthBias=0.0 rejects plate completely!
	FTexelSample PlateGrid[16];
	for (int32 i = 0; i < 16; ++i) { PlateGrid[i] = MakeNearPlate(0.01754f + 5.327e-7f, 0.01754f); }
	TestTrue(TEXT("Old default tolerance 1e-6 admits 0.2mm near plate"), EvaluateBlock4x4(PlateGrid, 200, 0, 0, 1e-6f, Mean));
	TestFalse(TEXT("Strict DepthBias=0.0 rejects 0.2mm near plate"), EvaluateBlock4x4(PlateGrid, 200, 0, 0, 0.0f, Mean));

	// 3. Silhouette-straddling 2x2 block (2 authorized taps, 2 near-plate rejected taps):
	// Old mean leaks light onto the plate; R1 rejects the entire 2x2 block (zero leak)!
	FTexelSample StraddleGrid[16];
	for (int32 i = 0; i < 16; ++i) { StraddleGrid[i] = MakeAuth(); }
	StraddleGrid[1 * 4 + 2] = MakeNearPlate(0.01754f + 5.327e-7f, 0.01754f); // (2,1) rejected
	StraddleGrid[2 * 4 + 2] = MakeNearPlate(0.01754f + 5.327e-7f, 0.01754f); // (2,2) rejected
	FTexelSample Straddle2x2[4] = {
		StraddleGrid[1 * 4 + 1], StraddleGrid[1 * 4 + 2],
		StraddleGrid[2 * 4 + 1], StraddleGrid[2 * 4 + 2]
	};
	TestTrue(TEXT("Old 2x2 mean leaks straddling block"), EvaluateBlockOldMean(Straddle2x2, 200, 0, 0.0f, Mean));
	TestFalse(TEXT("R1 rejects straddling block completely"), EvaluateBlock4x4(StraddleGrid, 200, 0, 0, 0.0f, Mean));

	// 4. R1b 3x3 allowed-mask erosion vs R1:
	// Inner 2x2 all allowed, but outer border texel (0,0) is occluded by foreground (stencil=200 still behind it!).
	// R1 allows inner 2x2; R1b checks depth visibility on outer border and rejects!
	FTexelSample ErodedGrid[16];
	for (int32 i = 0; i < 16; ++i) { ErodedGrid[i] = MakeAuth(); }
	ErodedGrid[0] = MakeNearPlate(0.02f, 0.00873f, 200);
	TestTrue(TEXT("R1 keeps inner 2x2 when outer border occluded"), EvaluateBlock4x4(ErodedGrid, 200, 0, 0, 0.0f, Mean));
	TestFalse(TEXT("R1b erodes when outer border fails depth visibility"), EvaluateBlock4x4(ErodedGrid, 200, 0, 1, 0.0f, Mean));

	// 5. Unjittered slanted surface (CustomZ != SceneZ everywhere) -> zero input under R1, passes under B1 StencilOnly
	FTexelSample UnjitteredGrid[16];
	for (int32 i = 0; i < 16; ++i) { UnjitteredGrid[i] = MakeNearPlate(0.00880f, 0.00873f, 200); }
	TestFalse(TEXT("R1 rejects unjittered mismatched depth"), EvaluateBlock4x4(UnjitteredGrid, 200, 0, 0, 0.0f, Mean));
	TestTrue(TEXT("B1 StencilOnly ignores depth mismatch when stencil matches"), EvaluateBlock4x4(UnjitteredGrid, 200, 0, 2, 0.0f, Mean));

	// 6. Stencil MatchMode: ExactId, Bitmask, AnyNonZero
	TestTrue(TEXT("ExactId match"), MatchStencil(200, 200, 0));
	TestFalse(TEXT("ExactId mismatch"), MatchStencil(201, 200, 0));
	TestTrue(TEXT("Bitmask match"), MatchStencil(0x05, 0x04, 1));
	TestFalse(TEXT("Bitmask mismatch"), MatchStencil(0x02, 0x04, 1));
	TestTrue(TEXT("AnyNonZero match"), MatchStencil(1, 200, 2));
	TestFalse(TEXT("AnyNonZero zero"), MatchStencil(0, 200, 2));

	return true;
}

// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTrueGlowPerfGovernorTest,
	"TrueGlow.PerfGovernor.TierConfigAndHysteresis",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTrueGlowPerfGovernorTest::RunTest(const FString& Parameters)
{
	const FTGTierConfig MinCfg = FTrueGlowPerfGovernor::GetTierConfig(ETGTier::Minimal);
	TestEqual(TEXT("Minimal levels"), MinCfg.Levels, 4);
	TestFalse(TEXT("Minimal streak off"), MinCfg.bStreak);
	TestFalse(TEXT("Minimal glare off"), MinCfg.bGlare);
	TestFalse(TEXT("Minimal flare off"), MinCfg.bFlare);

	const FTGTierConfig UltraCfg = FTrueGlowPerfGovernor::GetTierConfig(ETGTier::Ultra);
	TestEqual(TEXT("Ultra levels"), UltraCfg.Levels, 6);
	TestTrue(TEXT("Ultra streak on"), UltraCfg.bStreak);
	TestTrue(TEXT("Ultra glare on"), UltraCfg.bGlare);
	TestTrue(TEXT("Ultra flare on"), UltraCfg.bFlare);

	FScopedCVarInt CTier(TEXT("tg.Tier"), 0);
	TestEqual(TEXT("tg.Tier=0 overrides to Minimal"), FTrueGlowPerfGovernor::GetCurrentTier(), ETGTier::Minimal);

	return true;
}

// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTrueGlowPresetsTest,
	"TrueGlow.Presets.ApplyAllAndPreserveSourceMode",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTrueGlowPresetsTest::RunTest(const FString& Parameters)
{
	UTrueGlowSettings* S = NewObject<UTrueGlowSettings>();
	S->SourceMode = ETrueGlowSourceMode::SelectedLens;
	S->SourceStencilId = 123;
	S->bFilterGroundReflections = false;

	TestTrue(TEXT("Apply WuWa"), TrueGlowPresets::ApplyByName(TEXT("WuWa"), *S));
	TestTrue(TEXT("Apply Neon"), TrueGlowPresets::ApplyByName(TEXT("Neon"), *S));
	TestTrue(TEXT("Apply Combat"), TrueGlowPresets::ApplyByName(TEXT("Combat"), *S));
	TestTrue(TEXT("Apply Soft"), TrueGlowPresets::ApplyByName(TEXT("Soft"), *S));
	TestFalse(TEXT("Invalid preset returns false"), TrueGlowPresets::ApplyByName(TEXT("NonExistent"), *S));

	// Presets must never clobber SourceMode or SourceStencilId
	TestEqual(TEXT("SourceMode preserved across presets"), S->SourceMode, ETrueGlowSourceMode::SelectedLens);
	TestEqual(TEXT("SourceStencilId preserved across presets"), S->SourceStencilId, 123);
	TestFalse(TEXT("Ground filter opt-out preserved"), S->bFilterGroundReflections);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTrueGlowFocusTest,
	"TrueGlow.Settings.FocusedPresetsAndStreak",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTrueGlowFocusTest::RunTest(const FString& Parameters)
{
	UTrueGlowSettings* S = NewObject<UTrueGlowSettings>();
	S->bFlareEnabled = S->bGodRays = S->bSpeedLines = false;
	const FTrueGlowParams Defaults = S->BuildParams();
	TrueGlowPresets::ApplyByName(TEXT("WuWa"), *S);
	TestEqual(TEXT("Initial bloom matches preset"), Defaults.BloomIntensity, S->BloomIntensity);
	TestEqual(TEXT("Initial streak matches preset"), Defaults.StreakLength, S->StreakLength);
	TestEqual(TEXT("Initial star matches preset"), Defaults.GlareRadius, S->GlareRadius);
	TestTrue(TEXT("Stronger cores trigger streaks then stars"), S->StreakThresholdMul > 1.f && S->GlareThresholdMul > S->StreakThresholdMul);
	S->bBloomEnabled = false;
	S->GhostCount = 7;
	S->FlareIntensity = 1.75f;
	for (const TCHAR* Name : { TEXT("WuWa"), TEXT("Neon"), TEXT("Combat"), TEXT("Soft") })
	{
		TestTrue(Name, TrueGlowPresets::ApplyByName(Name, *S));
		TestTrue(TEXT("Preset enables bloom"), S->bBloomEnabled);
		TestFalse(TEXT("Preset leaves optional effects off"), S->bFlareEnabled || S->bGodRays || S->bSpeedLines);
	}
	TestEqual(TEXT("Preset tracks the applied look"), S->Preset, ETrueGlowPreset::Soft);
	S->bFlareEnabled = S->bGodRays = S->bSpeedLines = true;
	TrueGlowPresets::ApplyByName(TEXT("柔和"), *S);
	TestTrue(TEXT("Preset leaves opt-in effects on"), S->bFlareEnabled && S->bGodRays && S->bSpeedLines);
	TestEqual(TEXT("Keep ghost count"), S->GhostCount, 7);
	TestEqual(TEXT("Keep flare strength"), S->FlareIntensity, 1.75f);
	TrueGlowPresets::ApplyByName(TEXT("夜景霓虹"), *S);
	TestEqual(TEXT("Localized preset tracks the same look"), S->Preset, ETrueGlowPreset::Neon);
	const float PriorIntensity = S->BloomIntensity;
	TrueGlowPresets::ApplyByName(TEXT("Custom"), *S);
	TestEqual(TEXT("Switch to Custom"), S->Preset, ETrueGlowPreset::Custom);
	TestEqual(TEXT("Custom leaves look unchanged"), S->BloomIntensity, PriorIntensity);
	TestNotNull(TEXT("Vertical streak control"), FindFProperty<FBoolProperty>(S->GetClass(), TEXT("bVerticalStreak")));
	S->bVerticalStreak = false;
	TestFalse(TEXT("Horizontal snapshot"), S->BuildParams().bVerticalStreak);
	S->bVerticalStreak = true;
	TrueGlowPresets::ApplyByName(TEXT("Combat"), *S);
	TestTrue(TEXT("Preset keeps vertical direction"), S->BuildParams().bVerticalStreak);
	S->bFlareEnabled = S->bGodRays = false;
	FTrueGlowParams P = S->BuildParams();
	P.bEnabled = true;
	TestFalse(TEXT("No scene lights for the basic look"), P.NeedsSceneLights());
	P.bGodRays = true;
	P.GodRaysIntensity = 1.0f;
	P.bGodRaysUseOverride = false;
	TestTrue(TEXT("Rays need scene lights"), P.NeedsSceneLights());
	P.bGodRaysUseOverride = true;
	TestFalse(TEXT("Explicit ray origin skips the collector"), P.NeedsSceneLights());
	P.bFlareEnabled = true;
	TestTrue(TEXT("Flare needs scene lights"), P.NeedsSceneLights());
	P.bEnabled = false;
	TestFalse(TEXT("Disabled effect skips the collector"), P.NeedsSceneLights());
	S->bTakeOverEngineBloom = true;
	TestTrue(TEXT("Per-view bloom override enabled"), S->BuildParams().bTakeOverEngineBloom);
	S->bTakeOverEngineBloom = false;
	TestFalse(TEXT("Per-view bloom override disabled"), S->BuildParams().bTakeOverEngineBloom);
	return true;
}

// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTrueGlowBlueprintTagTest,
	"TrueGlow.Blueprint.TagPrimitiveHelper",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTrueGlowBlueprintTagTest::RunTest(const FString& Parameters)
{
	UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>();
	TestNotNull(TEXT("Transient UStaticMeshComponent created"), Comp);

	UTrueGlowBlueprintLibrary::SetPrimitiveTrueGlowTag(Comp, true, 200);
	TestTrue(TEXT("bRenderCustomDepth enabled"), Comp->bRenderCustomDepth);
	TestEqual(TEXT("CustomDepthStencilValue == 200"), Comp->CustomDepthStencilValue, 200);

	UTrueGlowBlueprintLibrary::SetPrimitiveTrueGlowTag(Comp, false, 0);
	TestFalse(TEXT("bRenderCustomDepth disabled"), Comp->bRenderCustomDepth);
	TestEqual(TEXT("CustomDepthStencilValue == 0"), Comp->CustomDepthStencilValue, 0);

	// Null safety
	UTrueGlowBlueprintLibrary::SetPrimitiveTrueGlowTag(nullptr, true, 200);

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
