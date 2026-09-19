// Copyright pengxiwei. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "SceneViewExtension.h"
#include "ScreenPass.h"
#include "TrueGlowTypes.h"

/**
 * TrueGlow 视图扩展：
 * 订阅 EPostProcessingPass::MotionBlur 的 after-pass 回调（5.7 中该调用点对应
 * BL_SceneColorBeforeBloom：TAA 之后、曝光/bloom/tonemap 之前的 HDR 线性段，
 * 且 PostProcessing.cpp 里无条件执行，与 4.26 行为一致），在回调里构建整条辉光 RDG 管线。
 * 本类所在模块必须以 PostConfigInit 相位加载（IMPLEMENT_GLOBAL_SHADER 的硬性要求）。
 */
class FTrueGlowViewExtension : public FSceneViewExtensionBase
{
public:
	FTrueGlowViewExtension(const FAutoRegister& AutoRegister);

	static TSharedRef<FTrueGlowViewExtension, ESPMode::ThreadSafe> Create();

	// ISceneViewExtension 接口
	virtual void SetupViewFamily(FSceneViewFamily& InViewFamily) override {}
	virtual void SetupView(FSceneViewFamily& InViewFamily, FSceneView& InView) override {}
	virtual void BeginRenderViewFamily(FSceneViewFamily& InViewFamily) override;

	// UE5.5+：IsActiveThisFrameInContext 更名为 IsActiveThisFrame_Internal。
	virtual bool IsActiveThisFrame_Internal(const FSceneViewExtensionContext& Context) const override;

	/**
	 * 引擎在 FPostProcessing::Process 开头对每个扩展调用；我们只认领 MotionBlur 槽位。
	 * UE5.5+ 签名多了 const FSceneView&。回调本体在渲染线程执行。
	 */
	virtual void SubscribeToPostProcessingPass(EPostProcessingPass Pass, const FSceneView& InView, FPostProcessingPassDelegateArray& InOutPassCallbacks, bool bIsPassEnabled) override;

private:
	FScreenPassTexture AfterMotionBlur_RenderThread(FRDGBuilder& GraphBuilder, const FSceneView& View, const FPostProcessMaterialInputs& Inputs);

	/** 游戏线程在 BeginRenderViewFamily 里刷新，渲染线程回调里加锁拷贝。 */
	FCriticalSection ParamsCS;
	FTrueGlowParams Params;
};
