// Copyright pengxiwei. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "TrueGlowSettings.h"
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
				CVar->Set(NewVal, ECVF_SetByCode);
			}
		}
		void Set(int32 NewVal)
		{
			if (CVar)
			{
				CVar->Set(NewVal, ECVF_SetByCode);
			}
		}
		~FScopedEditorCVarInt()
		{
			if (CVar)
			{
				CVar->Set(OldVal, ECVF_SetByCode);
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
				CVar->Set(NewVal, ECVF_SetByCode);
			}
		}
		~FScopedEditorCVarFloat()
		{
			if (CVar)
			{
				CVar->Set(OldVal, ECVF_SetByCode);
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

#endif // WITH_DEV_AUTOMATION_TESTS
