// Copyright pengxiwei. All Rights Reserved.

#include "TrueGlowViewExtension.h"
#include "TrueGlowCVars.h"
#include "TrueGlowShaderBridge.h"

#include "PostProcess/PostProcessMaterialInputs.h"

#include "SceneView.h"
#include "SceneInterface.h"
#include "Engine/World.h"

FTrueGlowViewExtension::FTrueGlowViewExtension(const FAutoRegister& AutoRegister)
	: FSceneViewExtensionBase(AutoRegister)
{
	Params = FTrueGlowShaderBridge::GetParamsSnapshot();
}

TSharedRef<FTrueGlowViewExtension, ESPMode::ThreadSafe> FTrueGlowViewExtension::Create()
{
	return FSceneViewExtensions::NewExtension<FTrueGlowViewExtension>();
}

void FTrueGlowViewExtension::BeginRenderViewFamily(FSceneViewFamily& InViewFamily)
{
	FScopeLock Lock(&ParamsCS);
	Params = FTrueGlowShaderBridge::GetParamsSnapshot();
}

bool FTrueGlowViewExtension::IsActiveThisFrame_Internal(const FSceneViewExtensionContext& Context) const
{
	return TrueGlowCVars::IsEnabled();
}

void FTrueGlowViewExtension::SubscribeToPostProcessingPass(
	EPostProcessingPass Pass,
	const FSceneView& InView,
	FPostProcessingPassDelegateArray& InOutPassCallbacks,
	bool bIsPassEnabled)
{
	if (Pass == EPostProcessingPass::MotionBlur)
	{
		InOutPassCallbacks.Add(FAfterPassCallbackDelegate::CreateRaw(
			this, &FTrueGlowViewExtension::AfterMotionBlur_RenderThread));
	}
}

FScreenPassTexture FTrueGlowViewExtension::AfterMotionBlur_RenderThread(
	FRDGBuilder& GraphBuilder,
	const FSceneView& View,
	const FPostProcessMaterialInputs& Inputs)
{
	// UE5.7/5.8：GetInput 返回 FScreenPassTextureSlice，需 CopyFromSlice 转回完整纹理引用
	FScreenPassTexture SceneColor = FScreenPassTexture::CopyFromSlice(
		GraphBuilder, Inputs.GetInput(EPostProcessMaterialInput::SceneColor));

	// ---- P0 守卫链：任何一条不过 = 原样返回输入（不渲染、不崩）----

	if (!SceneColor.IsValid() || SceneColor.Texture == nullptr)
	{
		return SceneColor;
	}

	FTrueGlowParams P;
	{
		FScopeLock Lock(&ParamsCS);
		P = Params;
	}

	if (!P.bEnabled)
	{
		return SceneColor;
	}

	// SceneCapture（反射、监控画面）默认旁路
	const bool bSkipSceneCapture = View.bIsSceneCapture && !P.bAllowSceneCapture;
	if (bSkipSceneCapture)
	{
		return SceneColor;
	}

	// 反射捕获无条件旁路：捕获纹理被材质/反射反复采样，带辉光会反馈污染
	if (View.bIsReflectionCapture)
	{
		return SceneColor;
	}

	// 世界类型白名单：材质编辑器预览、Niagara 预览、资产缩略图等不跑；
	// 主编辑器视口(Editor)、PIE、打包游戏(Game) 正常生效。
	if (View.Family && View.Family->Scene)
	{
		if (const UWorld* World = View.Family->Scene->GetWorld())
		{
			const EWorldType::Type WorldType = World->WorldType;
			if (WorldType != EWorldType::Editor && WorldType != EWorldType::Game && WorldType != EWorldType::PIE)
			{
				return SceneColor;
			}
		}
	}

	// 小视口跳过（规格 §1.0 第 4 条：<256px）
	const FIntPoint ViewSize = SceneColor.ViewRect.Size();
	if (ViewSize.X < 256 || ViewSize.Y < 256)
	{
		return SceneColor;
	}

	// ---- M0 直通基线：守卫全过后原样返回（零渲染、零崩溃的验证锚点）----
	// M1 起在守卫链之后构建六段管线。
	static bool bLoggedFirstFrame = false;
	if (!bLoggedFirstFrame)
	{
		bLoggedFirstFrame = true;
		UE_LOG(LogTemp, Log, TEXT("TrueGlowV2: guards passed, passthrough baseline active (%dx%d)."),
			ViewSize.X, ViewSize.Y);
	}

	RDG_EVENT_SCOPE(GraphBuilder, "TrueGlowV2");

	return SceneColor;
}
