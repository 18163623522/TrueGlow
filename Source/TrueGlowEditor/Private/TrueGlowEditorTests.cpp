// Copyright pengxiwei. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "TrueGlowSettings.h"
#include "TrueGlowPanel.h"
#include "IDetailsView.h"
#include "PropertyPath.h"
#include "Widgets/Input/SButton.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Editor.h"
#include "Engine/SceneCapture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "RenderingThread.h"

namespace
{
	struct FScopedEditorCVarInt
	{
		IConsoleVariable* CVar = nullptr;
		int32 OldVal = 0;
		FScopedEditorCVarInt(const TCHAR* Name, int32 NewVal)
		{
			CVar = IConsoleManager::Get().FindConsoleVariable(Name);
			if (CVar)
			{
				OldVal = CVar->GetInt();
				CVar->SetWithCurrentPriority(NewVal);
			}
		}
		void Set(int32 NewVal)
		{
			if (CVar)
			{
				CVar->SetWithCurrentPriority(NewVal);
			}
		}
		~FScopedEditorCVarInt()
		{
			if (CVar)
			{
				CVar->SetWithCurrentPriority(OldVal);
			}
		}
	};

	struct FScopedEditorCVarFloat
	{
		IConsoleVariable* CVar = nullptr;
		float OldVal = 0.0f;
		FScopedEditorCVarFloat(const TCHAR* Name, float NewVal)
		{
			CVar = IConsoleManager::Get().FindConsoleVariable(Name);
			if (CVar)
			{
				OldVal = CVar->GetFloat();
				CVar->SetWithCurrentPriority(NewVal);
			}
		}
		~FScopedEditorCVarFloat()
		{
			if (CVar)
			{
				CVar->SetWithCurrentPriority(OldVal);
			}
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTrueGlowGPUPipelineSmokeTest,
	"TrueGlow.Render.GPUPipelineSmoke",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTrueGlowGPUPipelineSmokeTest::RunTest(const FString& Parameters)
{
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	TestNotNull(TEXT("Editor world is valid"), World);
	if (!World)
	{
		return false;
	}

	UTextureRenderTarget2D* RT = NewObject<UTextureRenderTarget2D>(GetTransientPackage(), NAME_None, RF_Transient);
	TestNotNull(TEXT("Transient RenderTarget2D created"), RT);
	RT->InitCustomFormat(512, 512, PF_FloatRGBA, false);
	RT->UpdateResourceImmediate(true);

	FActorSpawnParameters SpawnParams;
	SpawnParams.ObjectFlags |= RF_Transient;
	ASceneCapture2D* CaptureActor = World->SpawnActor<ASceneCapture2D>(FVector::ZeroVector, FRotator::ZeroRotator, SpawnParams);
	TestNotNull(TEXT("Transient ASceneCapture2D spawned"), CaptureActor);
	if (!CaptureActor)
	{
		return false;
	}

	USceneCaptureComponent2D* CaptureComp = CaptureActor->GetCaptureComponent2D();
	TestNotNull(TEXT("SceneCaptureComponent2D valid"), CaptureComp);
	CaptureComp->TextureTarget = RT;
	CaptureComp->CaptureSource = SCS_FinalColorHDR;
	CaptureComp->bCaptureEveryFrame = false;
	CaptureComp->bCaptureOnMovement = false;

	UTrueGlowSettings* Settings = UTrueGlowSettings::Get();
	const bool bOldEnabled = Settings->bEnabled;
	const bool bOldAllowSceneCapture = Settings->bAllowSceneCapture;
	Settings->bEnabled = true;
	Settings->bAllowSceneCapture = true;

	{
		FScopedEditorCVarInt CEnable(TEXT("tg.Enable"), 1);
		FScopedEditorCVarInt CSourceMode(TEXT("tg.Source.Mode"), 0);
		FScopedEditorCVarInt CSourceFilter(TEXT("tg.Source.Filter"), 0);
		FScopedEditorCVarFloat CDepthBias(TEXT("tg.Source.DepthBias"), 0.0f);
		FScopedEditorCVarInt CFastPyramid(TEXT("tg.Perf.FastPyramid"), 1);
		FScopedEditorCVarInt CDebugStage(TEXT("tg.Debug.Stage"), 0);
		FScopedEditorCVarInt CCustomDepth(TEXT("r.CustomDepth"), 3);
		FScopedEditorCVarInt CCustomDepthJitter(TEXT("r.CustomDepthTemporalAAJitter"), 1);

		// 1. Legacy Fast
		CaptureComp->CaptureScene();
		FlushRenderingCommands();

		// A single bloom level must also provide a valid film-softness source.
		{
			TGuardValue<bool> Bloom(Settings->bBloomEnabled, true);
			TGuardValue<float> Soft(Settings->FilmSoftIntensity, 0.5f);
			FScopedEditorCVarInt Levels(TEXT("tg.Bloom.Levels"), 1);
			CaptureComp->CaptureScene();
			FlushRenderingCommands();
		}

		// 2. SelectedLens Strict R1
		CSourceMode.Set(1);
		CSourceFilter.Set(0);
		CaptureComp->CaptureScene();
		FlushRenderingCommands();

		// 3. SelectedLens Strict R1b
		CSourceFilter.Set(1);
		CaptureComp->CaptureScene();
		FlushRenderingCommands();

		// 4. SelectedLens Fail-Closed (r.CustomDepth = 0)
		CCustomDepth.Set(0);
		CaptureComp->CaptureScene();
		FlushRenderingCommands();

		// 5. Debug views 6, 7, 8 with r.CustomDepth = 3
		CCustomDepth.Set(3);
		CSourceFilter.Set(0);
		for (int32 Stage = 6; Stage <= 8; ++Stage)
		{
			CDebugStage.Set(Stage);
			CaptureComp->CaptureScene();
			FlushRenderingCommands();
		}
	}

	Settings->bEnabled = bOldEnabled;
	Settings->bAllowSceneCapture = bOldAllowSceneCapture;
	CaptureActor->Destroy();

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTrueGlowPanelTest,
	"TrueGlow.Editor.FocusedPanel",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTrueGlowPanelTest::RunTest(const FString& Parameters)
{
	auto* Settings = UTrueGlowSettings::Get();
	TGuardValue<TAttribute<bool>> RestoreBinding(Settings->PreviewBypass, TAttribute<bool>());
	const TSharedRef<STrueGlowPanel> Panel = SNew(STrueGlowPanel);
	auto GetFields = [&Panel]()
	{
		TSet<FName> Fields;
		for (const FPropertyPath& Path : Panel->DetailsView->GetPropertiesInOrderDisplayed())
		{
			Fields.Add(Path.GetRootProperty().Property->GetFName());
		}
		return Fields;
	};
	const TSet<FName> Quick = GetFields();
	TestTrue(TEXT("Quick bloom"), Quick.Contains(TEXT("BloomIntensity")));
	TestTrue(TEXT("Quick streak"), Quick.Contains(TEXT("StreakLength")));
	TestTrue(TEXT("Quick glare"), Quick.Contains(TEXT("GlareRadius")));
	TestTrue(TEXT("Quick source selection"), Quick.Contains(TEXT("SourceMode")));
	TestTrue(TEXT("Automatic ground reflection filtering is accessible"), Quick.Contains(TEXT("bFilterGroundReflections")));
	TestFalse(TEXT("No duplicate preset"), Quick.Contains(TEXT("Preset")));
	TestFalse(TEXT("No duplicate switch"), Quick.Contains(TEXT("bEnabled")));
	TestFalse(TEXT("Flare is advanced"), Quick.Contains(TEXT("bFlareEnabled")));
	TestFalse(TEXT("Speed lines are advanced"), Quick.Contains(TEXT("bSpeedLines")));
	TestFalse(TEXT("God rays are advanced"), Quick.Contains(TEXT("bGodRays")));
	TestTrue(TEXT("Direction is quick"), Quick.Contains(TEXT("bVerticalStreak")));
	Panel->SetAdvanced(true);
	const TSet<FName> Advanced = GetFields();
	TestTrue(TEXT("Advanced still supports flare"), Advanced.Contains(TEXT("bFlareEnabled")));
	TestTrue(TEXT("Advanced still supports rays"), Advanced.Contains(TEXT("bGodRays")));
	TestTrue(TEXT("Advanced still supports speed lines"), Advanced.Contains(TEXT("bSpeedLines")));
	TestTrue(TEXT("Advanced tuning"), Advanced.Contains(TEXT("BloomLevels")));
	TestFalse(TEXT("No duplicate intensity"), Advanced.Contains(TEXT("BloomIntensity")));
	Panel->SetAdvanced(false);
	TestTrue(TEXT("Return to quick page"), GetFields().Contains(TEXT("BloomIntensity")));

	{
		FScopedEditorCVarInt Selected(TEXT("tg.Source.Mode"), 1);
		FScopedEditorCVarInt StencilOnly(TEXT("tg.Source.Filter"), 2);
		FScopedEditorCVarInt Depth(TEXT("r.CustomDepth"), 3);
		FScopedEditorCVarInt Jitter(TEXT("r.CustomDepthTemporalAAJitter"), 0);
		Panel->RefreshStatus();
		TestFalse(TEXT("Stencil-only ignores jitter"), Panel->FixCustomDepthButton->GetVisibility().IsVisible());
	}
	Panel->RefreshStatus();

	TGuardValue<bool> Enable(UTrueGlowSettings::Get()->bEnabled, true);
	FScopedEditorCVarInt Console(TEXT("tg.Enable"), 0);
	const FKeyEvent Enter(EKeys::Enter, FModifierKeysState(), 0, false, 0, 0);
	SWidget& Compare = *Panel->CompareButton;
	Compare.OnKeyDown(Compare.GetCachedGeometry(), Enter);
	TestFalse(TEXT("Hold bypasses the snapshot"), UTrueGlowSettings::Get()->BuildParams().bEnabled);
	Compare.OnKeyUp(Compare.GetCachedGeometry(), Enter);
	TestTrue(TEXT("Release restores the snapshot"), UTrueGlowSettings::Get()->BuildParams().bEnabled);
	TestEqual(TEXT("Respect disabled console override"), Console.CVar->GetInt(), 0);
	Console.Set(1);
	Compare.OnKeyDown(Compare.GetCachedGeometry(), Enter);
	TestEqual(TEXT("No console writes during preview"), Console.CVar->GetInt(), 1);
	Compare.OnMouseCaptureLost(FCaptureLostEvent());
	TestTrue(TEXT("Capture loss restores the snapshot"), Settings->BuildParams().bEnabled);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
