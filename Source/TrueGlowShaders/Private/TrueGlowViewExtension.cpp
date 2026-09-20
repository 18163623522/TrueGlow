// Copyright pengxiwei. All Rights Reserved.

#include "TrueGlowViewExtension.h"
#include "TrueGlowPasses.h"
#include "TrueGlowCVars.h"
#include "TrueGlowShaderBridge.h"

#include "PostProcess/PostProcessMaterialInputs.h"

#include "GlobalShader.h"
#include "PixelShaderUtils.h"
#include "RenderGraph.h"
#include "RenderGraphUtils.h"
#include "SceneView.h"
#include "SceneInterface.h"
#include "Engine/World.h"
#include "RHI.h"
#include "RHIStaticStates.h"
#include "Shader.h"
#include "GPUProfiler.h"

// stat gpu 里的命名分组
DECLARE_GPU_STAT_NAMED(TrueGlowBloom, TEXT("TrueGlowV2.Bloom"));
DECLARE_GPU_STAT_NAMED(TrueGlowComposite, TEXT("TrueGlowV2.Composite"));

namespace
{
	// P0 铁律 1：所有中间纹理经唯一 helper 创建，双标志（RenderTargetable|ShaderResource）。
	// UE5.7/5.8：合成结果回引擎链路（CreateFromScreenPassTexture）要求显式 ShaderResource
	// 才能建 SRV，否则整条后处理链拿到 null 而断言（v1 踩过的坑）。
	FRDGTextureRef CreateTGTexture(FRDGBuilder& GraphBuilder, FIntPoint Extent, const TCHAR* Name)
	{
		const FRDGTextureDesc Desc = FRDGTextureDesc::Create2D(
			Extent, PF_FloatRGB, FClearValueBinding(FLinearColor::Black),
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

	const bool bSkipSceneCapture = View.bIsSceneCapture && !P.bAllowSceneCapture;
	if (bSkipSceneCapture)
	{
		return SceneColor;
	}

	if (View.bIsReflectionCapture)
	{
		return SceneColor;
	}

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

	const FIntPoint FullSize = SceneColor.ViewRect.Size();
	if (FullSize.X < 256 || FullSize.Y < 256)
	{
		return SceneColor;
	}

	// 逐段判断：所有段全关 = 直通零开销
	if (!P.bBloomEnabled && !P.bStreakEnabled && !P.bGlareEnabled && !P.bFlareEnabled &&
		!P.bGodRays && !P.bSpeedLines && P.FilmSoftIntensity <= 0.001f)
	{
		return SceneColor;
	}

	const FGlobalShaderMap* ShaderMap = GetGlobalShaderMap(View.GetFeatureLevel());
	FRHISamplerState* BilinearClampSampler = TStaticSamplerState<SF_Bilinear, AM_Clamp, AM_Clamp, AM_Clamp>::GetRHI();

	const int32 DebugStage = TrueGlowCVars::GetDebugStage_RenderThread();

	RDG_EVENT_SCOPE(GraphBuilder, "TrueGlowV2");

	const FIntPoint HalfSize = Halve(FullSize);
	const FScreenPassTextureViewportParameters SceneParams =
		GetScreenPassTextureViewportParameters(FScreenPassTextureViewport(SceneColor));
	const FScreenPassTextureViewportParameters HalfParams = GetExactViewportParams(HalfSize);

	static bool bLoggedFirstFrame = false;
	if (!bLoggedFirstFrame)
	{
		bLoggedFirstFrame = true;
		UE_LOG(LogTemp, Log, TEXT("TrueGlowV2: pipeline executing (%dx%d), bloom levels %d."),
			FullSize.X, FullSize.Y, P.BloomLevels);
	}

	// P0 铁律 2：被采样的纹理必须先被写入。BlackDummy 供"段被禁用时"的参数占位
	// 与调试纹理占位（5.7 RenderGraphValidation 会报 never written to 并连锁断言）。
	FRDGTextureRef BlackDummy = CreateTGTexture(GraphBuilder, FIntPoint(4, 4), TEXT("TG.Black"));
	AddClearRenderTargetPass(GraphBuilder, BlackDummy, FLinearColor::Black);

	// ------------------------------------------------------------------
	// S1 亮部提取 @1/2：Karis 平均 + 软阈值（所有段的共用输入）
	FRDGTextureRef BrightTex = nullptr;
	{
		// 引擎语义：Transform(Source, Destination) 把 Source UV 映射到 Destination UV。
		// 本 pass 需要"输出(1/2 res) UV → 场景 UV"，故 Source=Half、Destination=Scene
		// （传反时池化纹理会把场景内容压向左上角 → 辉光错位，v1 b8e79c6 教训）。
		const FVector4f InputUVScaleBias = GetUVTransformScaleBias(HalfParams, SceneParams);

		BrightTex = CreateTGTexture(GraphBuilder, HalfSize, TEXT("TG.Bright"));

		FTGBrightPassPS::FParameters* BPrm = GraphBuilder.AllocParameters<FTGBrightPassPS::FParameters>();
		BPrm->Input = SceneParams;
		BPrm->Output = HalfParams;
		BPrm->InputUVScaleBias = InputUVScaleBias;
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

	// ------------------------------------------------------------------
	// S2 泛光金字塔：COD13 降 × N 级 + 紧半径 tent 升（无每级高斯——"糊"的根治）
	FRDGTextureRef BloomResult = BlackDummy;
	FRDGTextureRef FilmSoftTexture = BlackDummy;
	if (P.bBloomEnabled)
	{
		RDG_GPU_STAT_SCOPE(GraphBuilder, TrueGlowBloom);

		const int32 EffectiveLevels = FMath::Clamp(P.BloomLevels, 1, 6);

		TArray<FRDGTextureRef, TInlineAllocator<8>> LevelTextures;
		TArray<FIntPoint, TInlineAllocator<8>> LevelExtents;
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

			TShaderMapRef<FTGBloomDownsamplePS> DShader(ShaderMap);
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
		FRDGTextureRef Current = LevelTextures[EffectiveLevels - 1];
		for (int32 i = EffectiveLevels - 2; i >= 0; --i)
		{
			const FIntPoint Extent = LevelExtents[i];
			FRDGTextureRef Target = CreateTGTexture(GraphBuilder, Extent, *FString::Printf(TEXT("TG.Bloom.Merge.L%d"), i));

			// 粗级（被合并的低分辨率层）的层级插值：i+1 / (N-1)，最粗级 = OuterTint
			const float LevelT = (EffectiveLevels > 1) ? float(i + 1) / float(EffectiveLevels - 1) : 1.0f;
			const FLinearColor Tint = FMath::Lerp(P.BloomInnerTint, P.BloomOuterTint, LevelT);

			FTGBloomUpsamplePS::FParameters* UPrm = GraphBuilder.AllocParameters<FTGBloomUpsamplePS::FParameters>();
			UPrm->Input = GetExactViewportParams(LevelExtents[i + 1]);
			UPrm->Output = GetExactViewportParams(Extent);
			UPrm->InputTexture = Current;            // 粗级
			UPrm->InputSampler = BilinearClampSampler;
			UPrm->HighTexture = LevelTextures[i];    // 细级（与输出同分辨率）
			UPrm->HighSampler = BilinearClampSampler;
			UPrm->Tint = ToTint4(Tint);
			UPrm->Weight = 1.0f;
			UPrm->RenderTargets[0] = FRenderTargetBinding(Target, ERenderTargetLoadAction::ENoAction);

			TShaderMapRef<FTGBloomUpsamplePS> UShader(ShaderMap);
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
			const int32 SoftLevel = FMath::Clamp(FMath::RoundToInt(P.FilmSoftRadius / 4.0f), 1, EffectiveLevels - 1);
			FilmSoftTexture = LevelTextures[SoftLevel];
		}
	}

	// ------------------------------------------------------------------
	// S3 横向光条 + S5 星芒（共用 1/4 分辨率基底）
	FRDGTextureRef StreakResult = BlackDummy;
	FRDGTextureRef GlareResult = BlackDummy;
	FRDGTextureRef FlareResult = BlackDummy;
	FRDGTextureRef GodRaysResult = BlackDummy;
	FRDGTextureRef SpeedLinesResult = BlackDummy;
	const bool bNeedQuarter = P.bStreakEnabled || P.bGlareEnabled || P.bFlareEnabled || P.bGodRays || P.bSpeedLines;
	if (bNeedQuarter)
	{
		RDG_GPU_STAT_SCOPE(GraphBuilder, TrueGlowStreak);

		const FIntPoint QuarterSize = Halve(HalfSize);
		FRDGTextureRef QuarterTex = CreateTGTexture(GraphBuilder, QuarterSize, TEXT("TG.Quarter"));

		FTGBloomDownsamplePS::FParameters* QPrm = GraphBuilder.AllocParameters<FTGBloomDownsamplePS::FParameters>();
		QPrm->Input = GetExactViewportParams(HalfSize);
		QPrm->Output = GetExactViewportParams(QuarterSize);
		QPrm->InputTexture = BrightTex;
		QPrm->InputSampler = BilinearClampSampler;
		QPrm->RenderTargets[0] = FRenderTargetBinding(QuarterTex, ERenderTargetLoadAction::ENoAction);

		TShaderMapRef<FTGBloomDownsamplePS> QShader(ShaderMap);
		FPixelShaderUtils::AddFullscreenPass(
			GraphBuilder, ShaderMap,
			RDG_EVENT_NAME("TG.Quarter %dx%d", QuarterSize.X, QuarterSize.Y),
			QShader, QPrm, FIntRect(FIntPoint::ZeroValue, QuarterSize));

		// 像素标定：参数按 1080 高度标定，随视口缩放；quarter 再 /4
		const float Scale1080 = float(FullSize.Y) / 1080.0f;

		FRDGTextureRef StreakStageTex[4] = { BlackDummy, BlackDummy, BlackDummy, BlackDummy };

		if (P.bStreakEnabled || P.bSpeedLines)
		{
			const float LengthQuarterPx = FMath::Max(8.0f, P.StreakLength * Scale1080 * 0.25f);
			const float BaseSpacing = LengthQuarterPx / 32.0f;                    // 4 级 × 4 tap 间距翻倍 → 总达 = 32×base
			const float Attenuation = FMath::Clamp(0.7f / FMath::Max(0.25f, P.StreakThickness), 0.05f, 2.0f);
			const float StreakCut = FMath::Max(0.0f, (P.StreakThresholdMul - 1.0f) * P.BloomThreshold);

			FRDGTextureRef StreakIn = QuarterTex;
			const uint32 StreakStageCount = FMath::Clamp(P.StreakStages, 2, 4);
			for (uint32 Stage = 0; Stage < StreakStageCount; ++Stage)
			{
				FRDGTextureRef Target = CreateTGTexture(GraphBuilder, QuarterSize, *FString::Printf(TEXT("TG.Streak.S%u"), Stage));
				StreakStageTex[Stage] = Target;

				FTGStreakPS::FParameters* SPrm = GraphBuilder.AllocParameters<FTGStreakPS::FParameters>();
				SPrm->Input = GetExactViewportParams(QuarterSize);
				SPrm->Output = GetExactViewportParams(QuarterSize);
				SPrm->InputTexture = StreakIn;
				SPrm->InputSampler = BilinearClampSampler;
				SPrm->ThresholdCut = StreakCut;
				SPrm->Tint = ToTint4(P.StreakTint);
				SPrm->Spacing = BaseSpacing * (1 << Stage);
				SPrm->Attenuation = Attenuation;
				SPrm->Stage = Stage;
				SPrm->RenderTargets[0] = FRenderTargetBinding(Target, ERenderTargetLoadAction::ENoAction);

				TShaderMapRef<FTGStreakPS> SShader(ShaderMap);
				FPixelShaderUtils::AddFullscreenPass(
					GraphBuilder, ShaderMap,
					RDG_EVENT_NAME("TG.Streak.S%u %dx%d", Stage, QuarterSize.X, QuarterSize.Y),
					SShader, SPrm, FIntRect(FIntPoint::ZeroValue, QuarterSize));

				StreakIn = Target;
			}
			StreakResult = StreakIn;
			// 级数不足 4 时用最深级补齐（速度线接口定长）
			for (uint32 Fill = StreakStageCount; Fill < 4; ++Fill)
			{
				StreakStageTex[Fill] = StreakStageTex[StreakStageCount - 1];
			}
		}

		if (P.bGlareEnabled)
		{
			const float RadiusQuarterPx = FMath::Max(2.0f, P.GlareRadius * Scale1080 * 0.25f);
			const float GlareCut = FMath::Max(0.0f, (P.GlareThresholdMul - 1.0f) * P.BloomThreshold);

			FRDGTextureRef Target = CreateTGTexture(GraphBuilder, QuarterSize, TEXT("TG.Glare"));

			FTGGlarePS::FParameters* GPrm = GraphBuilder.AllocParameters<FTGGlarePS::FParameters>();
			GPrm->Input = GetExactViewportParams(QuarterSize);
			GPrm->Output = GetExactViewportParams(QuarterSize);
			GPrm->InputTexture = QuarterTex;
			GPrm->InputSampler = BilinearClampSampler;
			GPrm->ThresholdCut = GlareCut;
			GPrm->Radius = RadiusQuarterPx;
			GPrm->Directions = FMath::Clamp(P.GlareDirections, 2, 12);
			GPrm->Taps = 6;
			GPrm->RenderTargets[0] = FRenderTargetBinding(Target, ERenderTargetLoadAction::ENoAction);

			TShaderMapRef<FTGGlarePS> GShader(ShaderMap);
			FPixelShaderUtils::AddFullscreenPass(
				GraphBuilder, ShaderMap,
				RDG_EVENT_NAME("TG.Glare %dx%d", QuarterSize.X, QuarterSize.Y),
				GShader, GPrm, FIntRect(FIntPoint::ZeroValue, QuarterSize));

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
		if (P.bSpeedLines && P.SpeedLinesIntensity > 0.001f)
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
	// ViewRect，输出纹理与输入同 extent、只写 ViewRect 子矩形（v1 de45f62 教训）。
	const FIntPoint SceneExtent = SceneColor.Texture->Desc.Extent;
	FRDGTextureRef OutTexture = CreateTGTexture(GraphBuilder, SceneExtent, TEXT("TG.SceneColorOut"));
	{
		RDG_GPU_STAT_SCOPE(GraphBuilder, TrueGlowComposite);

		const FScreenPassTextureViewportParameters OutParams =
			GetScreenPassTextureViewportParameters(FScreenPassTextureViewport(SceneColor));

		FRDGTextureRef DebugTexture = BlackDummy;
		int32 EffectiveDebugStage = 0;
		if (DebugStage == 1) { DebugTexture = BrightTex; EffectiveDebugStage = 1; }
		else if (DebugStage == 2) { DebugTexture = BloomResult; EffectiveDebugStage = 2; }
		else if (DebugStage == 3) { DebugTexture = StreakResult; EffectiveDebugStage = 3; }
		else if (DebugStage == 4) { DebugTexture = FlareResult; EffectiveDebugStage = 4; }
		else if (DebugStage == 5) { DebugTexture = GlareResult; EffectiveDebugStage = 5; }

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
		CPrm->StreakIntensity = P.bStreakEnabled ? FMath::Max(0.0f, P.StreakIntensity) : 0.0f;
		CPrm->GlareTexture = (EffectiveDebugStage == 5) ? BlackDummy : GlareResult;
		CPrm->GlareSampler = BilinearClampSampler;
		CPrm->GlareIntensity = P.bGlareEnabled ? FMath::Max(0.0f, P.GlareIntensity) : 0.0f;
		CPrm->FlareTexture = (EffectiveDebugStage == 4) ? BlackDummy : FlareResult;
		CPrm->FlareSampler = BilinearClampSampler;
		CPrm->FlareIntensity = P.bFlareEnabled ? FMath::Max(0.0f, P.FlareIntensity) : 0.0f;
		CPrm->GodRaysTexture = GodRaysResult;
		CPrm->GodRaysSampler = BilinearClampSampler;
		CPrm->GodRaysIntensity = P.bGodRays ? FMath::Max(0.0f, P.GodRaysIntensity) : 0.0f;
		CPrm->SpeedLinesTexture = SpeedLinesResult;
		CPrm->SpeedLinesSampler = BilinearClampSampler;
		CPrm->SpeedLinesIntensity = P.bSpeedLines ? FMath::Max(0.0f, P.SpeedLinesIntensity) : 0.0f;
		CPrm->FilmSoftTexture = FilmSoftTexture;
		CPrm->FilmSoftSampler = BilinearClampSampler;
		CPrm->LensDirtIntensity = P.LensDirtIntensity;
		CPrm->FilmSoftIntensity = P.bBloomEnabled ? FMath::Max(0.0f, P.FilmSoftIntensity) : 0.0f;
		CPrm->DualTintStrength = P.DualTintStrength;
		CPrm->WarmCoreColor = ToTint4(P.WarmCoreColor);
		CPrm->CoolFringeColor = ToTint4(P.CoolFringeColor);
		CPrm->BloomDispersion = P.ChromaticDispersion;
		CPrm->DebugTexture = DebugTexture;
		CPrm->DebugSampler = BilinearClampSampler;
		CPrm->DebugStage = EffectiveDebugStage;
		CPrm->BloomIntensity = P.bBloomEnabled ? FMath::Max(0.0f, P.BloomIntensity) : 0.0f;
		CPrm->GlowSaturation = P.GlowSaturation;
		CPrm->RenderTargets[0] = FRenderTargetBinding(OutTexture, ERenderTargetLoadAction::ENoAction);

		TShaderMapRef<FTGCompositePS> CShader(ShaderMap);
		FPixelShaderUtils::AddFullscreenPass(
			GraphBuilder, ShaderMap,
			RDG_EVENT_NAME("TG.Composite %dx%d", FullSize.X, FullSize.Y),
			CShader, CPrm, FIntRect(SceneColor.ViewRect.Min, SceneColor.ViewRect.Max));
	}

	return FScreenPassTexture(OutTexture, SceneColor.ViewRect);
}
