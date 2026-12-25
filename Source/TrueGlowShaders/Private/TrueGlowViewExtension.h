// Copyright pengxiwei. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "SceneViewExtension.h"
#include "ScreenPass.h"
#include "TrueGlowTypes.h"

class FPostOpaqueRenderParameters;

/**
 * TrueGlow v2 视图扩展：
 * 认领 EPostProcessingPass::MotionBlur 的 after-pass 回调（5.7/5.8 中该调用点对应
 * BL_SceneColorBeforeBloom：TAA 之后、曝光/bloom/tonemap 之前的 HDR 线性段，
 * PostProcessing.cpp 无条件执行——v1 已验证的唯一稳定 HDR 注入点）。
 * v2 六段管线全部在 AfterMotionBlur_RenderThread 内编排。
 * 模块必须 PostConfigInit 相位加载（IMPLEMENT_GLOBAL_SHADER 硬性要求）。
 */
class FTrueGlowViewExtension : public FSceneViewExtensionBase
{
public:
	FTrueGlowViewExtension(const FAutoRegister& AutoRegister);

	static TSharedRef<FTrueGlowViewExtension, ESPMode::ThreadSafe> Create();

	// ISceneViewExtension 接口
	virtual void SetupViewFamily(FSceneViewFamily& InViewFamily) override {}
	virtual void SetupView(FSceneViewFamily& InViewFamily, FSceneView& InView) override;
	virtual void BeginRenderViewFamily(FSceneViewFamily& InViewFamily) override {}
	virtual void PostRenderBasePassDeferred_RenderThread(FRDGBuilder& GraphBuilder, FSceneView& InView,
		const FRenderTargetBindingSlots& RenderTargets, TRDGUniformBufferRef<FSceneTextureUniformParameters> SceneTextures) override;
	static void CaptureGroundLighting(FPostOpaqueRenderParameters& Inputs);

	// UE5.5+：IsActiveThisFrameInContext 更名为 IsActiveThisFrame_Internal。
	virtual bool IsActiveThisFrame_Internal(const FSceneViewExtensionContext& Context) const override;

	virtual void SubscribeToPostProcessingPass(
		EPostProcessingPass Pass, const FSceneView& InView,
		FPostProcessingPassDelegateArray& InOutPassCallbacks, bool bIsPassEnabled) override;

private:
	FScreenPassTexture AfterMotionBlur_RenderThread(
		FRDGBuilder& GraphBuilder, const FSceneView& View,
		const FPostProcessMaterialInputs& Inputs);

	/** 游戏线程在 SetupView 里刷新，渲染线程回调里加锁拷贝。 */
	FCriticalSection ParamsCS;
	FTrueGlowParams Params;
};
