// Copyright pengxiwei. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * TrueGlow v2 渲染参数快照（POD）。
 * 游戏线程由 UTrueGlowSettings::BuildParams() 构建，经 FTrueGlowShaderBridge
 * 交给渲染线程；渲染线程只读不写。
 * 已落字段：总控 + 泛光（M1）。后续里程碑按段追加。
 */
struct FTrueGlowParams
{
	// ---- 总控 ----
	bool bEnabled = true;
	bool bAllowSceneCapture = false;

	// ---- S2 泛光 ----
	bool bBloomEnabled = true;
	float BloomIntensity = 1.1f;
	float BloomThreshold = 1.2f;
	float BloomKnee = 0.5f;
	int32 BloomLevels = 6;
	FLinearColor BloomInnerTint = FLinearColor(1.0f, 1.0f, 1.0f, 1.0f);
	FLinearColor BloomOuterTint = FLinearColor(0.85f, 0.92f, 1.08f, 1.0f);
	float GlowSaturation = 1.05f;

	// ---- S3 横向光条 ----
	bool bStreakEnabled = true;
	float StreakIntensity = 0.4f;
	FLinearColor StreakTint = FLinearColor(0.55f, 0.75f, 1.0f, 1.0f);
	float StreakLength = 420.0f;       // px @1080 高度标定
	float StreakThickness = 2.0f;      // px
	float StreakThresholdMul = 2.5f;   // 光条阈值 = BloomThreshold × Mul

	// ---- S5 星芒 ----
	bool bGlareEnabled = true;
	float GlareIntensity = 0.3f;
	int32 GlareDirections = 4;
	float GlareRadius = 48.0f;         // px @1080
	float GlareThresholdMul = 4.0f;
};
