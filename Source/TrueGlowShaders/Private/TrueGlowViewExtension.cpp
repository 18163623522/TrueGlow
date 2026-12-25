// Copyright pengxiwei. All Rights Reserved.

#include "TrueGlowViewExtension.h"
#include "TrueGlowPasses.h"
#include "TrueGlowCVars.h"
#include "TrueGlowShaderBridge.h"

#include "PostProcess/PostProcessMaterialInputs.h"
#include "SceneTexturesConfig.h"
#include "SystemTextures.h"

#include "GlobalShader.h"
#include "PixelShaderUtils.h"
#include "RenderGraph.h"
#include "RenderGraphUtils.h"
#include "RenderGraphBlackboard.h"
#include "RendererInterface.h"
#include "RenderUtils.h"
#include "SceneView.h"
#include "SceneInterface.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "RHI.h"
#include "RHIStaticStates.h"
#include "Shader.h"
#include "GPUProfiler.h"

// 全局着色器注册（单翻译单元）
IMPLEMENT_GLOBAL_SHADER(FTGBrightPassPS, "/Plugin/TrueGlow/Private/TG_BrightPass.usf", "MainPS", SF_Pixel);
IMPLEMENT_GLOBAL_SHADER(FTGGroundLightingPS, "/Plugin/TrueGlow/Private/TG_GroundLighting.usf", "MainPS", SF_Pixel);
IMPLEMENT_GLOBAL_SHADER(FTGLensCorePS, "/Plugin/TrueGlow/Private/TG_BloomDownsample.usf", "LensCorePS", SF_Pixel);
IMPLEMENT_GLOBAL_SHADER(FTGBrightSelectedPS, "/Plugin/TrueGlow/Private/TG_BrightSelected.usf", "MainPS", SF_Pixel);
IMPLEMENT_GLOBAL_SHADER(FTGSourceMaskDebugPS, "/Plugin/TrueGlow/Private/TG_SourceMaskDebug.usf", "MainPS", SF_Pixel);
IMPLEMENT_GLOBAL_SHADER(FTGBloomDownsamplePS, "/Plugin/TrueGlow/Private/TG_BloomDownsample.usf", "MainPS", SF_Pixel);
IMPLEMENT_GLOBAL_SHADER(FTGBloomUpsamplePS, "/Plugin/TrueGlow/Private/TG_BloomUpsample.usf", "MainPS", SF_Pixel);
IMPLEMENT_GLOBAL_SHADER(FTGStreakPS, "/Plugin/TrueGlow/Private/TG_Streak.usf", "MainPS", SF_Pixel);
IMPLEMENT_GLOBAL_SHADER(FTGGlarePS, "/Plugin/TrueGlow/Private/TG_Glare.usf", "MainPS", SF_Pixel);
IMPLEMENT_GLOBAL_SHADER(FTGFlarePS, "/Plugin/TrueGlow/Private/TG_Flare.usf", "MainPS", SF_Pixel);
IMPLEMENT_GLOBAL_SHADER(FTGBokehShapePS, "/Plugin/TrueGlow/Private/TG_BokehShape.usf", "MainPS", SF_Pixel);
IMPLEMENT_GLOBAL_SHADER(FTGGodRaysPS, "/Plugin/TrueGlow/Private/TG_GodRays.usf", "MainPS", SF_Pixel);
IMPLEMENT_GLOBAL_SHADER(FTGSpeedLinesPS, "/Plugin/TrueGlow/Private/TG_SpeedLines.usf", "MainPS", SF_Pixel);
IMPLEMENT_GLOBAL_SHADER(FTGCompositePS, "/Plugin/TrueGlow/Private/TG_Composite.usf", "MainPS", SF_Pixel);

// stat gpu 里的命名分组
DECLARE_GPU_STAT_NAMED(TrueGlowBright, TEXT("TrueGlowV2.Bright"));
DECLARE_GPU_STAT_NAMED(TrueGlowBloom, TEXT("TrueGlowV2.Bloom"));
DECLARE_GPU_STAT_NAMED(TrueGlowStreak, TEXT("TrueGlowV2.Streak"));
DECLARE_GPU_STAT_NAMED(TrueGlowComposite, TEXT("TrueGlowV2.Composite"));

// 单帧 RDG 数据。多视口和 SceneCapture 各自保存本视图的光照，不跨图缓存纹理。
struct FTGGroundViews
{
	struct FData
	{
		const FSceneView* View = nullptr;
		FRDGTextureRef BeforeLighting = nullptr;
		FRDGTextureRef GroundLighting = nullptr;
		float BrightStart = 0;
	};
	TMap<const void*, FData> Views;
	// 同一视图族的基础通道已经绘制完毕，分屏只复制一次。
	TMap<FRDGTextureRef, FRDGTextureRef> BaseCopies;
};
RDG_REGISTER_BLACKBOARD_STRUCT(FTGGroundViews);

namespace
{
	// P0 铁律 1：所有中间纹理经唯一 helper 创建，双标志（RenderTargetable|ShaderResource）。
	// UE5.7/5.8：合成结果回引擎链路（CreateFromScreenPassTexture）要求显式 ShaderResource
	// 才能建 SRV，否则整条后处理链拿到 null 而断言（v1 踩过的坑）。
	FRDGTextureRef CreateTGTexture(FRDGBuilder& GraphBuilder, FIntPoint Extent, const TCHAR* Name, EPixelFormat Format = PF_FloatRGB)
	{
		const FRDGTextureDesc Desc = FRDGTextureDesc::Create2D(
			Extent, Format, FClearValueBinding(FLinearColor::Black),
			TexCreate_RenderTargetable | TexCreate_ShaderResource);
		return GraphBuilder.CreateTexture(Desc, Name);
	}

	FScreenPassTextureViewportParameters GetExactViewportParams(FIntPoint Extent)
	{
		return GetScreenPassTextureViewportParameters(FScreenPassTextureViewport(Extent));
	}

	FVector4f ToTint4(const FLinearColor& Tint)
	{
		return FVector4f(FMath::Clamp(Tint.R, 0.0f, 8.0f), FMath::Clamp(Tint.G, 0.0f, 8.0f), FMath::Clamp(Tint.B, 0.0f, 8.0f), 1.0f);
	}

	// UE5.7 移除了 GetScreenPassTextureViewportTransform，本地保留其语义（v1 验证）：
	// Transform(Source, Destination) 把 Source UV 映射到 Destination UV。
	FVector4f GetUVTransformScaleBias(
		const FScreenPassTextureViewportParameters& Source,
		const FScreenPassTextureViewportParameters& Destination)
	{
		const FVector2f Scale = Destination.UVViewportSize / Source.UVViewportSize;
		const FVector2f Bias = Destination.UVViewportMin - Scale * Source.UVViewportMin;
		return FVector4f(Scale.X, Scale.Y, Bias.X, Bias.Y);
	}

	// P0 铁律 5：金字塔层级尺寸下限
	FIntPoint Halve(FIntPoint InSize)
	{
		FIntPoint Out = FIntPoint::DivideAndRoundUp(InSize, FIntPoint(2, 2));
		Out.X = FMath::Max(1, Out.X);
		Out.Y = FMath::Max(1, Out.Y);
		return Out;
	}

	FIntRect ClampRectToExtent(const FIntRect& Rect, const FIntPoint& Extent)
	{
		FIntRect Out;
		Out.Min.X = FMath::Clamp(Rect.Min.X, 0, FMath::Max(0, Extent.X - 1));
		Out.Min.Y = FMath::Clamp(Rect.Min.Y, 0, FMath::Max(0, Extent.Y - 1));
		Out.Max.X = FMath::Clamp(Rect.Max.X, Out.Min.X + 1, Extent.X);
		Out.Max.Y = FMath::Clamp(Rect.Max.Y, Out.Min.Y + 1, Extent.Y);
		return Out;
	}
}

FTrueGlowViewExtension::FTrueGlowViewExtension(const FAutoRegister& AutoRegister)
	: FSceneViewExtensionBase(AutoRegister)
{
	Params = FTrueGlowShaderBridge::GetParamsSnapshot();
}

TSharedRef<FTrueGlowViewExtension, ESPMode::ThreadSafe> FTrueGlowViewExtension::Create()
{
	return FSceneViewExtensions::NewExtension<FTrueGlowViewExtension>();
}

static bool CanRenderTrueGlow(const FSceneView& View, const FTrueGlowParams& P, FIntPoint Size)
{
	if (!P.bEnabled || Size.X < 256 || Size.Y < 256 || View.bIsReflectionCapture ||
		(View.bIsSceneCapture && !P.bAllowSceneCapture))
	{
		return false;
	}

	if (View.Family && View.Family->Scene)
	{
		if (const UWorld* World = View.Family->Scene->GetWorld())
		{
			const EWorldType::Type Type = World->WorldType;
			if (Type != EWorldType::Editor && Type != EWorldType::Game && Type != EWorldType::PIE)
			{
				return false;
			}
		}
	}

	return P.bBloomEnabled || P.bStreakEnabled || P.bGlareEnabled || P.bFlareEnabled ||
		P.bGodRays || P.bSpeedLines || P.FilmSoftIntensity > 0.001f;
}

void FTrueGlowViewExtension::SetupView(FSceneViewFamily& InViewFamily, FSceneView& InView)
{
	FTrueGlowParams Snapshot = FTrueGlowShaderBridge::GetParamsSnapshot();
	// UE 5.7 的原生泛光由视图最终设置控制。只在参与合成的视图中接管，避免写全局 CVar。
	if (Snapshot.bTakeOverEngineBloom && CanRenderTrueGlow(InView, Snapshot, InView.UnscaledViewRect.Size()))
	{
		InView.FinalPostProcessSettings.BloomIntensity = 0.0f;
	}

	FScopeLock Lock(&ParamsCS);
	Params = MoveTemp(Snapshot);
}

bool FTrueGlowViewExtension::IsActiveThisFrame_Internal(const FSceneViewExtensionContext& Context) const
{
	return TrueGlowCVars::IsEnabled();
}

void FTrueGlowViewExtension::PostRenderBasePassDeferred_RenderThread(FRDGBuilder& GraphBuilder, FSceneView& InView,
	const FRenderTargetBindingSlots& RenderTargets, TRDGUniformBufferRef<FSceneTextureUniformParameters> SceneTextures)
{
	float BrightStart;
	{
		FScopeLock Lock(&ParamsCS);
		if (!Params.bFilterGroundReflections || !CanRenderTrueGlow(InView, Params, InView.UnscaledViewRect.Size()))
		{
			return;
		}
		BrightStart = FMath::Max(0.f, Params.BloomThreshold - Params.BloomKnee);
	}
	FRDGTextureRef Color = RenderTargets[0].GetTexture();
	if (!HasBeenProduced(Color) || Color->Desc.NumSamples != 1 || Color->Desc.IsTextureArray() ||
		!InView.Family || !InView.Family->EngineShowFlags.Lighting ||
		IsForwardShadingEnabled(InView.GetShaderPlatform()))
	{
		return;
	}
	// 基础通道已含自发光。保留 HDR 颜色便于扣除后续的光照增量。
	auto& Data = GraphBuilder.Blackboard.GetOrCreate<FTGGroundViews>();
	auto& Entry = Data.Views.Add(&InView);
	Entry.View = &InView;
	Entry.BrightStart = BrightStart;
	auto& Copy = Data.BaseCopies.FindOrAdd(Color);
	if (!Copy)
	{
		Copy = CreateTGTexture(GraphBuilder, Color->Desc.Extent, TEXT("TG.BeforeLighting"));
		// RGBA 转 R11G11B10 时走光栅复制，显式指定输出大小。
		AddDrawTexturePass(GraphBuilder, InView, Color, Copy,
			FIntPoint::ZeroValue, FIntPoint::ZeroValue, Color->Desc.Extent);
	}
	Entry.BeforeLighting = Copy;
}

void FTrueGlowViewExtension::CaptureGroundLighting(FPostOpaqueRenderParameters& Inputs)
{
	FRDGBuilder& GraphBuilder = *Inputs.GraphBuilder;
	auto* Data = GraphBuilder.Blackboard.GetMutable<FTGGroundViews>();
	auto* Entry = Data ? Data->Views.Find(Inputs.Uid) : nullptr;
	if (!Entry || !Entry->View->ViewUniformBuffer || !HasBeenProduced(Inputs.ColorTexture) ||
		!HasBeenProduced(Inputs.DepthTexture) || Inputs.ViewportRect.IsEmpty() ||
		Inputs.DepthTexture->Desc.IsTextureArray() || Inputs.ColorTexture->Desc.IsTextureArray() ||
		Inputs.DepthTexture->Desc.NumSamples != 1 || Inputs.ColorTexture->Desc.NumSamples != 1 ||
		Inputs.ColorTexture->Desc.Extent != Entry->BeforeLighting->Desc.Extent ||
		Inputs.DepthTexture->Desc.Extent != Inputs.ColorTexture->Desc.Extent)
	{
		return;
	}

	const FIntPoint Extent = Inputs.ViewportRect.Size();
	// 与 SceneColor 的 HDR 精度一致，避免强高光相减后留下蓝色量化噪声。
	Entry->GroundLighting = CreateTGTexture(GraphBuilder, Extent, TEXT("TG.GroundLighting"), PF_FloatRGBA);
	auto* P = GraphBuilder.AllocParameters<FTGGroundLightingPS::FParameters>();
	P->View = Entry->View->ViewUniformBuffer;
	P->BaseColorTexture = Entry->BeforeLighting;
	P->OpaqueTexture = Inputs.ColorTexture;
	P->DepthTexture = Inputs.DepthTexture;
	P->ViewMin = Inputs.ViewportRect.Min;
	P->BrightStart = Entry->BrightStart;
	P->RenderTargets[0] = FRenderTargetBinding(Entry->GroundLighting, ERenderTargetLoadAction::ENoAction);
	const auto* Map = GetGlobalShaderMap(Entry->View->GetFeatureLevel());
	TShaderMapRef<FTGGroundLightingPS> Shader(Map);
	FPixelShaderUtils::AddFullscreenPass(GraphBuilder, Map, RDG_EVENT_NAME("TG.GroundLighting"),
		Shader, P, FIntRect(FIntPoint::ZeroValue, Extent));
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

	const FIntPoint FullSize = SceneColor.ViewRect.Size();
	if (!CanRenderTrueGlow(View, P, FullSize))
	{
		return SceneColor;
	}

	const FGlobalShaderMap* ShaderMap = GetGlobalShaderMap(View.GetFeatureLevel());
	FRHISamplerState* BilinearClampSampler = TStaticSamplerState<SF_Bilinear, AM_Clamp, AM_Clamp, AM_Clamp>::GetRHI();
	FRHISamplerState* PointClampSampler = TStaticSamplerState<SF_Point, AM_Clamp, AM_Clamp, AM_Clamp>::GetRHI();

	const int32 DebugStage = TrueGlowCVars::GetDebugStage_RenderThread();
	const bool bSelectedLens = (P.SourceMode == 1);
	const int32 SelectFilter = FMath::Clamp(P.SourceFilterMode, 0, 2);

	// ------------------------------------------------------------------
	// SelectedLens 身份资源校验（R4-B2：失效即严闭零辉光，绝不回退全屏）
	const FSceneTextureUniformParameters* SceneTextures = nullptr;
	FIntRect DepthViewRect = SceneColor.ViewRect;
	if (bSelectedLens)
	{
		static const auto* CVarCustomDepth = IConsoleManager::Get().FindConsoleVariable(TEXT("r.CustomDepth"));
		static const auto* CVarCustomDepthJitter = IConsoleManager::Get().FindConsoleVariable(TEXT("r.CustomDepthTemporalAAJitter"));
		const int32 CustomDepthMode = CVarCustomDepth ? CVarCustomDepth->GetInt() : 0;
		const int32 CustomDepthJitter = CVarCustomDepthJitter ? CVarCustomDepthJitter->GetInt() : 1;

		SceneTextures = Inputs.SceneTextures.SceneTextures ? Inputs.SceneTextures.SceneTextures->GetContents() : nullptr;
		const bool bHasDepthAndStencil =
			(CustomDepthMode == 3) &&
			SceneTextures != nullptr &&
			SceneTextures->SceneDepthTexture != nullptr &&
			SceneTextures->CustomDepthTexture != nullptr &&
			SceneTextures->CustomStencilTexture != nullptr &&
			SceneTextures->CustomDepthTexture != GSystemTextures.GetDepthDummy(GraphBuilder) &&
			SceneTextures->CustomDepthTexture->Desc.Extent.X >= 256 &&
			SceneTextures->CustomDepthTexture->Desc.Extent.Y >= 256 &&
			SceneTextures->CustomDepthTexture->Desc.Extent == SceneTextures->SceneDepthTexture->Desc.Extent;

		const bool bTemporalAA = (View.AntiAliasingMethod == AAM_TemporalAA || View.AntiAliasingMethod == AAM_TSR);
		const bool bJitterMismatch =
			P.RequiresDepthJitter() &&
			bTemporalAA &&
			(CustomDepthJitter == 0);

		if (!bHasDepthAndStencil || bJitterMismatch)
		{
			static bool bLoggedIdentityFailClosed = false;
			if (!bLoggedIdentityFailClosed)
			{
				bLoggedIdentityFailClosed = true;
				UE_LOG(LogTemp, Warning,
					TEXT("TrueGlowV2: SelectedLens fail-closed (r.CustomDepth=%d, CustomDepthValid=%d, JitterMismatch=%d). Zero glow emitted."),
					CustomDepthMode, bHasDepthAndStencil ? 1 : 0, bJitterMismatch ? 1 : 0);
			}

			// 若处于诊断视图 7/8，输出显式黑帧以便测试观测；否则零开销直通原图
			if (DebugStage == 7 || DebugStage == 8)
			{
				FScreenPassTexture OutTarget;
				if (Inputs.OverrideOutput.IsValid())
				{
					OutTarget = FScreenPassTexture(Inputs.OverrideOutput.Texture, Inputs.OverrideOutput.ViewRect);
				}
				else
				{
					OutTarget = FScreenPassTexture(CreateTGTexture(GraphBuilder, SceneColor.Texture->Desc.Extent, TEXT("TG.SceneColorOut")), SceneColor.ViewRect);
				}
				AddClearRenderTargetPass(GraphBuilder, OutTarget.Texture, FLinearColor::Black, OutTarget.ViewRect);
				return OutTarget;
			}
			return SceneColor;
		}

		// 计算 DepthViewRect（兼容 TSR/ScreenPercentage 与 1:1 非缩放视口）
		const FScreenPassTextureSlice VelocitySlice = Inputs.GetInput(EPostProcessMaterialInput::Velocity);
		const FIntPoint DepthExtent = SceneTextures->SceneDepthTexture->Desc.Extent;
		if (VelocitySlice.IsValid() && VelocitySlice.ViewRect.Size().X >= 64 && VelocitySlice.ViewRect.Size().Y >= 64)
		{
			DepthViewRect = ClampRectToExtent(VelocitySlice.ViewRect, DepthExtent);
		}
		else
		{
			DepthViewRect = ClampRectToExtent(SceneColor.ViewRect, DepthExtent);
		}
	}

	RDG_EVENT_SCOPE(GraphBuilder, "TrueGlowV2");

	const FIntPoint HalfSize = Halve(FullSize);
	const float Scale1080 = float(FullSize.Y) / 1080.0f;
	const FScreenPassTextureViewportParameters SceneParams =
		GetScreenPassTextureViewportParameters(FScreenPassTextureViewport(SceneColor));
	const FScreenPassTextureViewportParameters HalfParams = GetExactViewportParams(HalfSize);

	static bool bLoggedFirstFrame = false;
	if (!bLoggedFirstFrame)
	{
		bLoggedFirstFrame = true;
		UE_LOG(LogTemp, Log, TEXT("TrueGlowV2: pipeline executing (%dx%d), bloom levels %d, source=%s, fast=%d."),
			FullSize.X, FullSize.Y, P.BloomLevels, bSelectedLens ? TEXT("SelectedLens") : TEXT("Legacy"), P.bFastPyramid ? 1 : 0);
	}

	// 使用系统内置黑纹理占位，消除每帧 TG.Black 清除 pass
	FRDGTextureRef BlackDummy = GSystemTextures.GetBlackDummy(GraphBuilder);

	// ------------------------------------------------------------------
	// S1 亮部提取 @1/2：SelectedLens（严格 R1/R1b/B1）或 Legacy（4 点软阈值）
	FRDGTextureRef BrightTex = CreateTGTexture(GraphBuilder, HalfSize, TEXT("TG.Bright"));
	FRDGTextureRef SourceMaskTex = BlackDummy;
	{
		RDG_GPU_STAT_SCOPE(GraphBuilder, TrueGlowBright);

		if (bSelectedLens)
		{
			const uint32 bExactMatch = (DepthViewRect == SceneColor.ViewRect) ? 1u : 0u;
			const uint32 StencilId = static_cast<uint32>(FMath::Clamp(P.SourceStencilId, 0, 255));
			const uint32 MatchMode = static_cast<uint32>(FMath::Clamp(P.SourceStencilMatchMode, 0, 2));
			const float DepthBias = FMath::Max(0.0f, P.SourceDepthBias);

			FTGBrightSelectedPS::FParameters* BPrm = GraphBuilder.AllocParameters<FTGBrightSelectedPS::FParameters>();
			BPrm->Output = HalfParams;
			BPrm->SceneColorTexture = SceneColor.Texture;
			BPrm->SceneDepthTexture = SceneTextures->SceneDepthTexture;
			BPrm->CustomDepthTexture = SceneTextures->CustomDepthTexture;
			BPrm->CustomStencilTexture = SceneTextures->CustomStencilTexture;
			BPrm->ColorRectMin = SceneColor.ViewRect.Min;
			BPrm->ColorRectMax = SceneColor.ViewRect.Max;
			BPrm->ColorRectSize = SceneColor.ViewRect.Size();
			BPrm->DepthRectMin = DepthViewRect.Min;
			BPrm->DepthRectMax = DepthViewRect.Max;
			BPrm->DepthRectSize = DepthViewRect.Size();
			BPrm->bDepthMatchesColor = bExactMatch;
			BPrm->StencilId = StencilId;
			BPrm->StencilMatchMode = MatchMode;
			BPrm->DepthBias = DepthBias;
			BPrm->Threshold = P.BloomThreshold;
			BPrm->Knee = P.BloomKnee;
			BPrm->RenderTargets[0] = FRenderTargetBinding(BrightTex, ERenderTargetLoadAction::ENoAction);

			FTGBrightSelectedPS::FPermutationDomain PermVector;
			PermVector.Set<FTGBrightSelectedPS::FFilterMode>(SelectFilter);
			TShaderMapRef<FTGBrightSelectedPS> BShader(ShaderMap, PermVector);
			FPixelShaderUtils::AddFullscreenPass(
				GraphBuilder, ShaderMap,
				RDG_EVENT_NAME("TG.BrightSelected %dx%d", HalfSize.X, HalfSize.Y),
				BShader, BPrm, FIntRect(FIntPoint::ZeroValue, HalfSize));

			if (DebugStage == 7)
			{
				SourceMaskTex = CreateTGTexture(GraphBuilder, FullSize, TEXT("TG.SourceMask"));
				FTGSourceMaskDebugPS::FParameters* MPrm = GraphBuilder.AllocParameters<FTGSourceMaskDebugPS::FParameters>();
				MPrm->Output = GetExactViewportParams(FullSize);
				MPrm->SceneDepthTexture = SceneTextures->SceneDepthTexture;
				MPrm->CustomDepthTexture = SceneTextures->CustomDepthTexture;
				MPrm->CustomStencilTexture = SceneTextures->CustomStencilTexture;
				MPrm->ColorRectMin = SceneColor.ViewRect.Min;
				MPrm->ColorRectMax = SceneColor.ViewRect.Max;
				MPrm->ColorRectSize = SceneColor.ViewRect.Size();
				MPrm->DepthRectMin = DepthViewRect.Min;
				MPrm->DepthRectMax = DepthViewRect.Max;
				MPrm->DepthRectSize = DepthViewRect.Size();
				MPrm->bDepthMatchesColor = bExactMatch;
				MPrm->StencilId = StencilId;
				MPrm->StencilMatchMode = MatchMode;
				MPrm->DepthBias = DepthBias;
				MPrm->RenderTargets[0] = FRenderTargetBinding(SourceMaskTex, ERenderTargetLoadAction::ENoAction);

				FTGSourceMaskDebugPS::FPermutationDomain MaskPerm;
				MaskPerm.Set<FTGSourceMaskDebugPS::FFilterMode>(SelectFilter);
				TShaderMapRef<FTGSourceMaskDebugPS> MShader(ShaderMap, MaskPerm);
				FPixelShaderUtils::AddFullscreenPass(
					GraphBuilder, ShaderMap,
					RDG_EVENT_NAME("TG.SourceMaskDebug %dx%d", FullSize.X, FullSize.Y),
					MShader, MPrm, FIntRect(FIntPoint::ZeroValue, FullSize));
			}
		}
		else
		{
			// 引擎语义：Transform(Source, Destination) 把 Source UV 映射到 Destination UV。
			// 本 pass 需要"输出(1/2 res) UV → 场景 UV"，故 Source=Half、Destination=Scene
			const FVector4f InputUVScaleBias = GetUVTransformScaleBias(HalfParams, SceneParams);

			FTGBrightPassPS::FParameters* BPrm = GraphBuilder.AllocParameters<FTGBrightPassPS::FParameters>();
			BPrm->Input = SceneParams;
			BPrm->Output = HalfParams;
			BPrm->InputUVScaleBias = InputUVScaleBias;
			const auto* Ground = GraphBuilder.Blackboard.Get<FTGGroundViews>();
			const auto* Entry = Ground && P.bFilterGroundReflections ? Ground->Views.Find(&View) : nullptr;
			BPrm->bFilterGround = Entry && Entry->GroundLighting ? 1u : 0u;
			BPrm->GroundTexture = BPrm->bFilterGround ? Entry->GroundLighting : BlackDummy;
			// 从当前颜色缓冲映射到该视图的原始分辨率，补回 TAA/TSR 的采样偏移。
			BPrm->GroundUVScaleBias = GetUVTransformScaleBias(SceneParams, HalfParams);
			const FVector2D Jitter = View.ViewMatrices.GetTemporalAAJitter();
			BPrm->GroundUVScaleBias.Z += float(Jitter.X * 0.5);
			BPrm->GroundUVScaleBias.W -= float(Jitter.Y * 0.5);
			BPrm->GroundFootprint = FVector2f::ZeroVector;
			BPrm->TranslucencyTexture = GSystemTextures.GetBlackAlphaOneDummy(GraphBuilder);
			BPrm->TranslucencyUVScaleBias = FVector4f(0, 0, 0.5f, 0.5f);
			BPrm->TranslucencyUVBounds = FVector4f(0, 0, 1, 1);
			if (BPrm->bFilterGround)
			{
				if (View.AntiAliasingMethod == AAM_TemporalAA || View.AntiAliasingMethod == AAM_TSR)
				{
					const FIntPoint Size = Entry->GroundLighting->Desc.Extent;
					BPrm->GroundFootprint = FVector2f(0.85f / Size.X, 0.85f / Size.Y);
				}
				const auto Separate = Inputs.GetInput(EPostProcessMaterialInput::SeparateTranslucency);
				if (Separate.IsValid() && !Separate.ViewRect.IsEmpty())
				{
					const auto Trans = FScreenPassTexture::CopyFromSlice(GraphBuilder, Separate);
					const auto VP = GetScreenPassTextureViewportParameters(FScreenPassTextureViewport(Trans));
					BPrm->TranslucencyTexture = Trans.Texture;
					BPrm->TranslucencyUVScaleBias = GetUVTransformScaleBias(SceneParams, VP);
					BPrm->TranslucencyUVBounds = FVector4f(VP.UVViewportBilinearMin, VP.UVViewportBilinearMax);
				}
			}
			BPrm->InputTexture = SceneColor.Texture;
			BPrm->InputSampler = BilinearClampSampler;
			BPrm->Threshold = P.BloomThreshold;
			BPrm->Knee = P.BloomKnee;
			BPrm->RenderTargets[0] = FRenderTargetBinding(BrightTex, ERenderTargetLoadAction::ENoAction);

			TShaderMapRef<FTGBrightPassPS> BShader(ShaderMap);
			FPixelShaderUtils::AddFullscreenPass(
				GraphBuilder, ShaderMap,
				RDG_EVENT_NAME("TG.Bright %dx%d", HalfSize.X, HalfSize.Y),
				BShader, BPrm, FIntRect(FIntPoint::ZeroValue, HalfSize));
		}
	}

	// ------------------------------------------------------------------
	// S2 泛光金字塔：L1 用 COD13 抗闪烁，L2..L5 可选 5-tap；升采样可选 4-tap 双线性 Tent
	FRDGTextureRef BloomResult = BlackDummy;
	FRDGTextureRef FilmSoftTexture = BlackDummy;
	TArray<FRDGTextureRef, TInlineAllocator<8>> LevelTextures;
	TArray<FIntPoint, TInlineAllocator<8>> LevelExtents;

	if (P.bBloomEnabled)
	{
		RDG_GPU_STAT_SCOPE(GraphBuilder, TrueGlowBloom);

		const int32 EffectiveLevels = FMath::Clamp(P.BloomLevels, 1, 6);
		LevelTextures.Reserve(EffectiveLevels);
		LevelExtents.Reserve(EffectiveLevels);

		LevelTextures.Add(BrightTex);          // L0 = 亮部图（1/2 分辨率）
		LevelExtents.Add(HalfSize);

		for (int32 i = 1; i < EffectiveLevels; ++i)
		{
			const FIntPoint Extent = Halve(LevelExtents[i - 1]);
			FRDGTextureRef Target = CreateTGTexture(GraphBuilder, Extent, *FString::Printf(TEXT("TG.Bloom.L%d"), i));

			FTGBloomDownsamplePS::FParameters* DPrm = GraphBuilder.AllocParameters<FTGBloomDownsamplePS::FParameters>();
			DPrm->Input = GetExactViewportParams(LevelExtents[i - 1]);
			DPrm->Output = GetExactViewportParams(Extent);
			DPrm->InputTexture = LevelTextures[i - 1];
			DPrm->InputSampler = BilinearClampSampler;
			DPrm->RenderTargets[0] = FRenderTargetBinding(Target, ERenderTargetLoadAction::ENoAction);

			FTGBloomDownsamplePS::FPermutationDomain DownPerm;
			DownPerm.Set<FTGBloomDownsamplePS::FFastDownsample>(P.bFastPyramid && i >= 2);
			TShaderMapRef<FTGBloomDownsamplePS> DShader(ShaderMap, DownPerm);
			FPixelShaderUtils::AddFullscreenPass(
				GraphBuilder, ShaderMap,
				RDG_EVENT_NAME("TG.Bloom.Down.L%d %dx%d", i, Extent.X, Extent.Y),
				DShader, DPrm, FIntRect(FIntPoint::ZeroValue, Extent));

			LevelTextures.Add(Target);
			LevelExtents.Add(Extent);
		}

		// 高级：bokeh 形状整形（作用于足够粗的层；级由细到粗排列，<16px 的层跳过）
		if (P.BloomShapeKind >= 0 && P.BloomShapeMix > 0.001f)
		{
			const uint32 ShapeRadius = static_cast<uint32>(FMath::Clamp(FMath::RoundToInt(P.BloomShapeRadius), 1, 16));
			for (int32 i = 0; i < EffectiveLevels; ++i)
			{
				if (LevelExtents[i].X < 16 || LevelExtents[i].Y < 16)
				{
					break;
				}
				FRDGTextureRef Target = CreateTGTexture(GraphBuilder, LevelExtents[i], *FString::Printf(TEXT("TG.Shape.L%d"), i));

				FTGBokehShapePS::FParameters* ShPrm = GraphBuilder.AllocParameters<FTGBokehShapePS::FParameters>();
				ShPrm->Input = GetExactViewportParams(LevelExtents[i]);
				ShPrm->Output = GetExactViewportParams(LevelExtents[i]);
				ShPrm->InputTexture = LevelTextures[i];
				ShPrm->InputSampler = BilinearClampSampler;
				ShPrm->Radius = ShapeRadius;
				ShPrm->Shape = FMath::Clamp(P.BloomShapeKind, 0, 2);
				ShPrm->Mix = P.BloomShapeMix;
				ShPrm->RenderTargets[0] = FRenderTargetBinding(Target, ERenderTargetLoadAction::ENoAction);

				TShaderMapRef<FTGBokehShapePS> ShShader(ShaderMap);
				FPixelShaderUtils::AddFullscreenPass(
					GraphBuilder, ShaderMap,
					RDG_EVENT_NAME("TG.Shape.L%d %dx%d", i, LevelExtents[i].X, LevelExtents[i].Y),
					ShShader, ShPrm, FIntRect(FIntPoint::ZeroValue, LevelExtents[i]));

				LevelTextures[i] = Target;
			}
		}

		// 升采样合并（coarse → fine），粗级贡献按 InnerTint→OuterTint 渐层染色
		const float MidStretchX = FMath::Clamp(P.MidHaloStretchX, 0.25f, 4.0f);
		FRDGTextureRef Current = LevelTextures[EffectiveLevels - 1];
		for (int32 i = EffectiveLevels - 2; i >= 0; --i)
		{
			const FIntPoint Extent = LevelExtents[i];
			FRDGTextureRef Target = CreateTGTexture(GraphBuilder, Extent, *FString::Printf(TEXT("TG.Bloom.Merge.L%d"), i));

			// 粗级（被合并的低分辨率层）的层级插值：i+1 / (N-1)，最粗级 = OuterTint
			const float LevelT = (EffectiveLevels > 1) ? float(i + 1) / float(EffectiveLevels - 1) : 1.0f;
			const FLinearColor Tint = FMath::Lerp(P.BloomInnerTint, P.BloomOuterTint, LevelT);
			const float Spread = i < 2 ? 1.f : FMath::Clamp(Scale1080, 0.85f, 1.85f);
			const FVector2f SampleScale((i >= 1 && i <= 2 ? MidStretchX : 1.f) * Spread, Spread);

			FTGBloomUpsamplePS::FParameters* UPrm = GraphBuilder.AllocParameters<FTGBloomUpsamplePS::FParameters>();
			UPrm->Input = GetExactViewportParams(LevelExtents[i + 1]);
			UPrm->Output = GetExactViewportParams(Extent);
			UPrm->InputTexture = Current;            // 粗级
			UPrm->InputSampler = BilinearClampSampler;
			UPrm->HighTexture = LevelTextures[i];    // 细级（与输出同分辨率）
			UPrm->HighSampler = BilinearClampSampler;
			UPrm->Tint = ToTint4(Tint);
			UPrm->Weight = 0.92f; // 粗层逐级减弱，避免大面积亮源叠出一片光雾。
			UPrm->SampleScale = SampleScale;
			UPrm->RenderTargets[0] = FRenderTargetBinding(Target, ERenderTargetLoadAction::ENoAction);

			FTGBloomUpsamplePS::FPermutationDomain UpPerm;
			UpPerm.Set<FTGBloomUpsamplePS::FFastUpsample>(P.bFastPyramid);
			TShaderMapRef<FTGBloomUpsamplePS> UShader(ShaderMap, UpPerm);
			FPixelShaderUtils::AddFullscreenPass(
				GraphBuilder, ShaderMap,
				RDG_EVENT_NAME("TG.Bloom.Merge.L%d %dx%d", i, Extent.X, Extent.Y),
				UShader, UPrm, FIntRect(FIntPoint::ZeroValue, Extent));

			Current = Target;
		}
		BloomResult = Current;

		// 电影柔光源：按半径取对应粗级的层
		if (P.FilmSoftIntensity > 0.001f)
		{
			const int32 SoftLevel = EffectiveLevels == 1 ? 0 : FMath::Clamp(FMath::RoundToInt(P.FilmSoftRadius / 4.0f), 1, EffectiveLevels - 1);
			FilmSoftTexture = LevelTextures[SoftLevel];
		}
	}

	// ------------------------------------------------------------------
	// S3 光条 + S5 星芒（共用 1/4 分辨率基底；若金字塔已生成 L1 则直接复用）
	FRDGTextureRef StreakResult = BlackDummy;
	FRDGTextureRef GlareResult = BlackDummy;
	FRDGTextureRef FlareResult = BlackDummy;
	FRDGTextureRef GodRaysResult = BlackDummy;
	FRDGTextureRef SpeedLinesResult = BlackDummy;
	const bool bNeedStreak = P.bStreakEnabled && (P.StreakIntensity > 0.0001f || DebugStage == 3);
	const bool bNeedGlare = P.bGlareEnabled && (P.GlareIntensity > 0.0001f || DebugStage == 5);
	const bool bNeedSpeedLines = P.bSpeedLines && P.SpeedLinesIntensity > 0.001f;
	const bool bNeedLensCore = bNeedStreak || bNeedGlare || bNeedSpeedLines;
	const bool bNeedQuarter =
		(P.bFlareEnabled && P.Lights.Num() > 0 && (P.FlareIntensity > 0.0001f || P.HaloIntensity > 0.0001f)) ||
		(P.bGodRays && P.GodRaysIntensity > 0.001f);

	if (bNeedQuarter || bNeedLensCore)
	{
		RDG_GPU_STAT_SCOPE(GraphBuilder, TrueGlowStreak);

		const FIntPoint QuarterSize = Halve(HalfSize);
		auto Downsample = [&](FRDGTextureRef Input, const TCHAR* Name)
		{
			const FIntPoint Size = Halve(Input->Desc.Extent);
			FRDGTextureRef Target = CreateTGTexture(GraphBuilder, Size, Name);

			FTGBloomDownsamplePS::FParameters* QPrm = GraphBuilder.AllocParameters<FTGBloomDownsamplePS::FParameters>();
			QPrm->Input = GetExactViewportParams(Input->Desc.Extent);
			QPrm->Output = GetExactViewportParams(Size);
			QPrm->InputTexture = Input;
			QPrm->InputSampler = BilinearClampSampler;
			QPrm->RenderTargets[0] = FRenderTargetBinding(Target, ERenderTargetLoadAction::ENoAction);

			FTGBloomDownsamplePS::FPermutationDomain QPerm;
			QPerm.Set<FTGBloomDownsamplePS::FFastDownsample>(P.bFastPyramid);
			TShaderMapRef<FTGBloomDownsamplePS> QShader(ShaderMap, QPerm);
			FPixelShaderUtils::AddFullscreenPass(
				GraphBuilder, ShaderMap,
				RDG_EVENT_NAME("TG.LensDownsample %dx%d", Size.X, Size.Y),
				QShader, QPrm, FIntRect(FIntPoint::ZeroValue, Size));
			return Target;
		};
		FRDGTextureRef QuarterTex = BlackDummy;
		if (bNeedQuarter)
		{
			const bool bReuse = LevelTextures.Num() >= 2 && LevelExtents[1] == QuarterSize && !(P.BloomShapeKind >= 0 && P.BloomShapeMix > 0.001f);
			QuarterTex = bReuse ? LevelTextures[1] : Downsample(BrightTex, TEXT("TG.Quarter"));
		}

		// 亮芯只提取一次。先分离两个阈值，再进行方向采样，防止亚像素移动改变射线总亮度。
		FRDGTextureRef StreakCore = nullptr;
		FRDGTextureRef GlareCore = nullptr;
		if (bNeedLensCore)
		{
			StreakCore = CreateTGTexture(GraphBuilder, QuarterSize, TEXT("TG.StreakCore"));
			GlareCore = CreateTGTexture(GraphBuilder, QuarterSize, TEXT("TG.GlareCore"));
			auto* Core = GraphBuilder.AllocParameters<FTGLensCorePS::FParameters>();
			Core->Input = HalfParams;
			Core->Output = GetExactViewportParams(QuarterSize);
			Core->InputTexture = BrightTex;
			Core->InputSampler = BilinearClampSampler;
			Core->LensCuts = FVector2f(FMath::Max(0.f, P.StreakThresholdMul - 1.f), FMath::Max(0.f, P.GlareThresholdMul - 1.f)) * P.BloomThreshold;
			Core->RenderTargets[0] = FRenderTargetBinding(StreakCore, ERenderTargetLoadAction::ENoAction);
			Core->RenderTargets[1] = FRenderTargetBinding(GlareCore, ERenderTargetLoadAction::ENoAction);
			TShaderMapRef<FTGLensCorePS> CoreShader(ShaderMap);
			FPixelShaderUtils::AddFullscreenPass(GraphBuilder, ShaderMap, RDG_EVENT_NAME("TG.LensCore"),
				CoreShader, Core, FIntRect(FIntPoint::ZeroValue, QuarterSize));
		}

		FRDGTextureRef StreakStageTex[4] = { BlackDummy, BlackDummy, BlackDummy, BlackDummy };

		if (bNeedStreak || bNeedSpeedLines)
		{
			const float LengthQuarterPx = FMath::Max(8.0f, P.StreakLength * Scale1080 * 0.25f);
			const float HalfWidth = FMath::Max(0.0f, P.StreakThickness * Scale1080 * 0.125f);

			const uint32 StreakStageCount = FMath::Clamp(P.StreakStages, 2, 4);
			const float StepRatio = 3.0f;
			const float Span = (FMath::Pow(StepRatio, float(StreakStageCount)) - 1.f) / (StepRatio - 1.f);
			const float BaseSpacing = LengthQuarterPx / (StepRatio * Span);
			auto AddStreakChain = [&](bool bVertical)
			{
				FRDGTextureRef StreakIn = StreakCore;
				float Spacing = BaseSpacing;
				for (uint32 Stage = 0; Stage < StreakStageCount; ++Stage)
				{
					FRDGTextureRef Target = CreateTGTexture(GraphBuilder, QuarterSize, *FString::Printf(TEXT("TG.Streak.S%u"), Stage));
					StreakStageTex[Stage] = Target;

					FTGStreakPS::FParameters* SPrm = GraphBuilder.AllocParameters<FTGStreakPS::FParameters>();
					SPrm->Input = GetExactViewportParams(QuarterSize);
					SPrm->Output = GetExactViewportParams(QuarterSize);
					SPrm->InputTexture = StreakIn;
					SPrm->InputSampler = BilinearClampSampler;
					SPrm->Tint = ToTint4(P.StreakTint);
					SPrm->SampleStep = bVertical ? FVector2f(0.0f, Spacing) : FVector2f(Spacing, 0.0f);
					Spacing *= StepRatio;
					SPrm->HalfWidth = HalfWidth;
					SPrm->Stage = Stage;
					SPrm->RenderTargets[0] = FRenderTargetBinding(Target, ERenderTargetLoadAction::ENoAction);

					TShaderMapRef<FTGStreakPS> SShader(ShaderMap);
					FPixelShaderUtils::AddFullscreenPass(
						GraphBuilder, ShaderMap,
						RDG_EVENT_NAME("TG.Streak.S%u %dx%d", Stage, QuarterSize.X, QuarterSize.Y),
						SShader, SPrm, FIntRect(FIntPoint::ZeroValue, QuarterSize));

					StreakIn = Target;
				}
				return StreakIn;
			};

			const bool bVerticalStreak = bNeedStreak && P.bVerticalStreak;
			StreakResult = AddStreakChain(bVerticalStreak);
			// 速度线沿用原来的横向基底。仅在两种效果同时需要不同方向时分开计算。
			if (bVerticalStreak && bNeedSpeedLines)
			{
				AddStreakChain(false);
			}
			// 级数不足 4 时用最深级补齐（速度线接口定长）
			for (uint32 Fill = StreakStageCount; Fill < 4; ++Fill)
			{
				StreakStageTex[Fill] = StreakStageTex[StreakStageCount - 1];
			}
		}

		if (bNeedGlare)
		{
			// 让射线沿途采样间距不超过约 1.4 像素。大半径或快速档先降采样，
			// 不按屏幕分辨率无限增加射线读取次数。
			const float RadiusLimit = P.StreakStages <= 2 ? 32.f : 64.f;
			float Radius = FMath::Max(2.f, P.GlareRadius * Scale1080 * 0.25f);
			while (Radius > RadiusLimit && GlareCore->Desc.Extent.GetMin() > 8)
			{
				GlareCore = Downsample(GlareCore, TEXT("TG.GlareMip"));
				Radius *= 0.5f;
			}
			const FIntPoint Size = GlareCore->Desc.Extent;
			FRDGTextureRef Target = CreateTGTexture(GraphBuilder, Size, TEXT("TG.Glare"));

			FTGGlarePS::FParameters* GPrm = GraphBuilder.AllocParameters<FTGGlarePS::FParameters>();
			GPrm->Input = GetExactViewportParams(Size);
			GPrm->Output = GetExactViewportParams(Size);
			GPrm->InputTexture = GlareCore;
			GPrm->InputSampler = BilinearClampSampler;
			GPrm->Radius = Radius;
			GPrm->Directions = FMath::Clamp(P.GlareDirections, 2, 12);
			GPrm->Taps = FMath::Clamp(FMath::CeilToInt(Radius * 0.72f), 6, 48);
			GPrm->RenderTargets[0] = FRenderTargetBinding(Target, ERenderTargetLoadAction::ENoAction);

			TShaderMapRef<FTGGlarePS> GShader(ShaderMap);
			FPixelShaderUtils::AddFullscreenPass(
				GraphBuilder, ShaderMap,
				RDG_EVENT_NAME("TG.Glare %dx%d", Size.X, Size.Y),
				GShader, GPrm, FIntRect(FIntPoint::ZeroValue, Size));

			GlareResult = Target;
		}

		// ---- S4 镜头光斑：光源投影 + 遮挡调制 ----
		if (P.bFlareEnabled && P.Lights.Num() > 0)
		{
			// 光源世界位置 → 屏幕UV（本视图）
			TArray<FVector4f, TInlineAllocator<16>> LightScreen;
			for (const FTrueGlowLight& L : P.Lights)
			{
				const FVector WorldPos = L.bDirectional
					? View.ViewLocation - L.Dir * 100000.0
					: L.WorldPos;
				const FPlane Clip = View.ViewMatrices.GetViewProjectionMatrix().TransformFVector4(FVector4(WorldPos, 1.0f));
				if (Clip.W <= 0.0)
				{
					LightScreen.Add(FVector4f(0, 0, 0, 0));   // 相机后方 → 离屏
					continue;
				}
				const float NdcX = Clip.X / Clip.W;
				const float NdcY = Clip.Y / Clip.W;
				FVector2f UVs(NdcX * 0.5f + 0.5f, 0.5f - NdcY * 0.5f);
				LightScreen.Add(FVector4f(
					UVs.X, UVs.Y,
					FMath::Clamp(L.Intensity / 20000.0f, 0.05f, 1.0f),
					1.0f));
			}
			while (LightScreen.Num() < 16)
			{
				LightScreen.Add(FVector4f(0, 0, 0, 0));
			}

			FRDGTextureRef Target = CreateTGTexture(GraphBuilder, QuarterSize, TEXT("TG.Flare"));

			FTGFlarePS::FParameters* FPrm = GraphBuilder.AllocParameters<FTGFlarePS::FParameters>();
			FPrm->Input = GetExactViewportParams(QuarterSize);
			FPrm->Output = GetExactViewportParams(QuarterSize);
			FPrm->OcclusionTexture = QuarterTex;
			FPrm->OcclusionSampler = BilinearClampSampler;
			for (int32 li = 0; li < 16; ++li)
			{
				FPrm->LightScreen[li] = LightScreen[li];
			}
			FPrm->LightCount = FMath::Min(P.Lights.Num(), 16);
			FPrm->GhostIntensity = FMath::Max(0.0f, P.FlareIntensity);
			FPrm->GhostSpacing = P.GhostSpacing;
			FPrm->GhostDispersal = P.GhostDispersal;
			FPrm->GhostCount = FMath::Clamp(P.GhostCount, 1, 8);
			FPrm->HaloIntensity = P.HaloIntensity;
			FPrm->HaloRadius = P.HaloRadius;
			FPrm->RenderTargets[0] = FRenderTargetBinding(Target, ERenderTargetLoadAction::ENoAction);

			TShaderMapRef<FTGFlarePS> FShader(ShaderMap);
			FPixelShaderUtils::AddFullscreenPass(
				GraphBuilder, ShaderMap,
				RDG_EVENT_NAME("TG.Flare %dx%d", QuarterSize.X, QuarterSize.Y),
				FShader, FPrm, FIntRect(FIntPoint::ZeroValue, QuarterSize));

			FlareResult = Target;
		}

		// ---- 高级：GodRays（径向体积光束；光源 = 蓝图覆盖 或 最亮灯投影）----
		if (P.bGodRays && P.GodRaysIntensity > 0.001f)
		{
			FVector2f LightUV(P.GodRaysLightPos);
			if (!P.bGodRaysUseOverride && P.Lights.Num() > 0)
			{
				const FTrueGlowLight& L = P.Lights[0];
				const FVector WorldPos = L.bDirectional ? View.ViewLocation - L.Dir * 100000.0 : L.WorldPos;
				const FPlane Clip = View.ViewMatrices.GetViewProjectionMatrix().TransformFVector4(FVector4(WorldPos, 1.0f));
				if (Clip.W > 0.0)
				{
					LightUV = FVector2f(Clip.X / Clip.W * 0.5f + 0.5f, 0.5f - Clip.Y / Clip.W * 0.5f);
				}
			}

			FRDGTextureRef Target = CreateTGTexture(GraphBuilder, QuarterSize, TEXT("TG.GodRays"));

			FTGGodRaysPS::FParameters* RPrm = GraphBuilder.AllocParameters<FTGGodRaysPS::FParameters>();
			RPrm->Input = GetExactViewportParams(QuarterSize);
			RPrm->Output = GetExactViewportParams(QuarterSize);
			RPrm->InputTexture = QuarterTex;
			RPrm->InputSampler = BilinearClampSampler;
			RPrm->LightPos = LightUV;
			RPrm->RayLength = P.GodRaysLength;
			RPrm->Decay = P.GodRaysDecay;
			RPrm->Density = P.GodRaysDensity;
			RPrm->RenderTargets[0] = FRenderTargetBinding(Target, ERenderTargetLoadAction::ENoAction);

			TShaderMapRef<FTGGodRaysPS> RShader(ShaderMap);
			FPixelShaderUtils::AddFullscreenPass(
				GraphBuilder, ShaderMap,
				RDG_EVENT_NAME("TG.GodRays %dx%d", QuarterSize.X, QuarterSize.Y),
				RShader, RPrm, FIntRect(FIntPoint::ZeroValue, QuarterSize));

			GodRaysResult = Target;
		}

		// ---- 高级：速度线（v1 算法，光条级联纹理驱动）----
		if (bNeedSpeedLines)
		{
			const float Rad = FMath::DegreesToRadians(P.SpeedLinesAngle);
			const float Sigma = FMath::Max(0.5f, 1.5f * Scale1080 * 0.25f);

			FRDGTextureRef Target = CreateTGTexture(GraphBuilder, QuarterSize, TEXT("TG.SpeedLines"));

			FTGSpeedLinesPS::FParameters* LPrm = GraphBuilder.AllocParameters<FTGSpeedLinesPS::FParameters>();
			LPrm->Input = GetExactViewportParams(QuarterSize);
			LPrm->Output = GetExactViewportParams(QuarterSize);
			LPrm->StreakMip0 = StreakStageTex[0];
			LPrm->StreakMip0Sampler = BilinearClampSampler;
			LPrm->StreakMip1 = StreakStageTex[1];
			LPrm->StreakMip1Sampler = BilinearClampSampler;
			LPrm->StreakMip2 = StreakStageTex[2];
			LPrm->StreakMip2Sampler = BilinearClampSampler;
			LPrm->StreakMip3 = StreakStageTex[3];
			LPrm->StreakMip3Sampler = BilinearClampSampler;
			LPrm->DirPixel = FVector2f(FMath::Cos(Rad), FMath::Sin(Rad));
			LPrm->D0 = 2.0f;
			LPrm->MaxDist = FMath::Max(16.0f, P.SpeedLinesLength * Scale1080 * 0.25f);
			LPrm->Taps = 24;
			LPrm->HalfCount = FMath::Clamp((P.SpeedLinesCount - 1) / 2, 0, 8);
			LPrm->SpacingTexels = FMath::Max(2.0f, P.SpeedLinesSpacing * Scale1080 * 0.25f);
			LPrm->Sigma = Sigma;
			LPrm->RenderTargets[0] = FRenderTargetBinding(Target, ERenderTargetLoadAction::ENoAction);

			TShaderMapRef<FTGSpeedLinesPS> LShader(ShaderMap);
			FPixelShaderUtils::AddFullscreenPass(
				GraphBuilder, ShaderMap,
				RDG_EVENT_NAME("TG.SpeedLines %dx%d", QuarterSize.X, QuarterSize.Y),
				LShader, LPrm, FIntRect(FIntPoint::ZeroValue, QuarterSize));

			SpeedLinesResult = Target;
		}
	}

	// ------------------------------------------------------------------
	// S6 全分辨率合成。
	// 引擎约定（PostProcessMotionBlur.cpp 先例）：pass 返回必须保留输入 SceneColor 的
	// ViewRect，输出纹理与输入同 extent、只写 ViewRect 子矩形；若 OverrideOutput 有效则直接复用。
	FScreenPassTexture OutScreenPass;
	if (Inputs.OverrideOutput.IsValid())
	{
		OutScreenPass = FScreenPassTexture(Inputs.OverrideOutput.Texture, Inputs.OverrideOutput.ViewRect);
	}
	else
	{
		OutScreenPass = FScreenPassTexture(
			CreateTGTexture(GraphBuilder, SceneColor.Texture->Desc.Extent, TEXT("TG.SceneColorOut")),
			SceneColor.ViewRect);
	}

	{
		RDG_GPU_STAT_SCOPE(GraphBuilder, TrueGlowComposite);

		const FScreenPassTextureViewportParameters OutParams =
			GetScreenPassTextureViewportParameters(FScreenPassTextureViewport(OutScreenPass));

		FRDGTextureRef DebugTexture = BlackDummy;
		int32 EffectiveDebugStage = 0;
		if (DebugStage == 1) { DebugTexture = BrightTex; EffectiveDebugStage = 1; }
		else if (DebugStage == 2) { DebugTexture = BloomResult; EffectiveDebugStage = 2; }
		else if (DebugStage == 3) { DebugTexture = StreakResult; EffectiveDebugStage = 3; }
		else if (DebugStage == 4) { DebugTexture = FlareResult; EffectiveDebugStage = 4; }
		else if (DebugStage == 5) { DebugTexture = GlareResult; EffectiveDebugStage = 5; }
		else if (DebugStage == 6) { EffectiveDebugStage = 6; }
		else if (DebugStage == 7) { DebugTexture = SourceMaskTex; EffectiveDebugStage = 7; }
		else if (DebugStage == 8) { DebugTexture = BrightTex; EffectiveDebugStage = 8; }

		const float StreakInt = (P.bStreakEnabled && EffectiveDebugStage != 3) ? FMath::Max(0.0f, P.StreakIntensity) : 0.0f;
		const float GlareInt = (P.bGlareEnabled && EffectiveDebugStage != 5) ? FMath::Max(0.0f, P.GlareIntensity) : 0.0f;
		const float FlareInt = (P.bFlareEnabled && EffectiveDebugStage != 4) ? FMath::Max(0.0f, P.FlareIntensity) : 0.0f;
		const float GodRaysInt = P.bGodRays ? FMath::Max(0.0f, P.GodRaysIntensity) : 0.0f;
		const float SpeedLinesInt = P.bSpeedLines ? FMath::Max(0.0f, P.SpeedLinesIntensity) : 0.0f;
		const float FilmSoftInt = P.bBloomEnabled ? FMath::Max(0.0f, P.FilmSoftIntensity) : 0.0f;

		const bool bUseAux = (StreakInt > 0.0001f || GlareInt > 0.0001f || FlareInt > 0.0001f || GodRaysInt > 0.0001f || SpeedLinesInt > 0.0001f);
		const bool bUseCinematic = (P.ChromaticDispersion > 0.001f || P.LensDirtIntensity > 0.001f || P.DualTintStrength > 0.001f || FilmSoftInt > 0.001f);
		const bool bUseDebug = (EffectiveDebugStage >= 1 && EffectiveDebugStage <= 8);

		FTGCompositePS::FParameters* CPrm = GraphBuilder.AllocParameters<FTGCompositePS::FParameters>();
		CPrm->Scene = SceneParams;
		CPrm->Output = OutParams;
		CPrm->SceneUVScaleBias = FVector4f(
			SceneParams.UVViewportSize.X, SceneParams.UVViewportSize.Y,
			SceneParams.UVViewportMin.X, SceneParams.UVViewportMin.Y);
		CPrm->SceneTexture = SceneColor.Texture;
		CPrm->SceneSampler = BilinearClampSampler;
		CPrm->BloomTexture = (EffectiveDebugStage == 2) ? BlackDummy : BloomResult;
		CPrm->BloomSampler = BilinearClampSampler;
		CPrm->StreakTexture = (EffectiveDebugStage == 3) ? BlackDummy : StreakResult;
		CPrm->StreakSampler = BilinearClampSampler;
		CPrm->StreakIntensity = StreakInt;
		CPrm->GlareTexture = (EffectiveDebugStage == 5) ? BlackDummy : GlareResult;
		CPrm->GlareSampler = BilinearClampSampler;
		CPrm->GlareIntensity = GlareInt;
		CPrm->FlareTexture = (EffectiveDebugStage == 4) ? BlackDummy : FlareResult;
		CPrm->FlareSampler = BilinearClampSampler;
		CPrm->FlareIntensity = FlareInt;
		CPrm->GodRaysTexture = GodRaysResult;
		CPrm->GodRaysSampler = BilinearClampSampler;
		CPrm->GodRaysIntensity = GodRaysInt;
		CPrm->SpeedLinesTexture = SpeedLinesResult;
		CPrm->SpeedLinesSampler = BilinearClampSampler;
		CPrm->SpeedLinesIntensity = SpeedLinesInt;
		CPrm->FilmSoftTexture = FilmSoftTexture;
		CPrm->FilmSoftSampler = BilinearClampSampler;
		CPrm->LensDirtIntensity = P.LensDirtIntensity;
		CPrm->FilmSoftIntensity = FilmSoftInt;
		CPrm->DualTintStrength = P.DualTintStrength;
		CPrm->WarmCoreColor = ToTint4(P.WarmCoreColor);
		CPrm->CoolFringeColor = ToTint4(P.CoolFringeColor);
		CPrm->BloomDispersion = P.ChromaticDispersion;
		CPrm->DebugTexture = DebugTexture;
		CPrm->DebugSampler = BilinearClampSampler;
		CPrm->DebugPointSampler = PointClampSampler;
		CPrm->DebugStage = EffectiveDebugStage;
		CPrm->BloomIntensity = P.bBloomEnabled ? FMath::Max(0.0f, P.BloomIntensity) : 0.0f;
		CPrm->GlowSaturation = P.GlowSaturation;
		CPrm->RenderTargets[0] = FRenderTargetBinding(OutScreenPass.Texture, ERenderTargetLoadAction::ENoAction);

		FTGCompositePS::FPermutationDomain CompPerm;
		CompPerm.Set<FTGCompositePS::FUseAuxChannels>(bUseAux);
		CompPerm.Set<FTGCompositePS::FUseCinematicFx>(bUseCinematic);
		CompPerm.Set<FTGCompositePS::FUseDebugView>(bUseDebug);
		TShaderMapRef<FTGCompositePS> CShader(ShaderMap, CompPerm);
		FPixelShaderUtils::AddFullscreenPass(
			GraphBuilder, ShaderMap,
			RDG_EVENT_NAME("TG.Composite %dx%d", OutScreenPass.ViewRect.Width(), OutScreenPass.ViewRect.Height()),
			CShader, CPrm, OutScreenPass.ViewRect);
	}

	return OutScreenPass;
}
