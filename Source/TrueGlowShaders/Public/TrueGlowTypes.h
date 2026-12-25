// Copyright pengxiwei. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/** 单个可驱动光斑的场景光源（游戏线程收集，随参数快照送渲染线程）。 */
struct FTrueGlowLight
{
	FVector WorldPos = FVector::ZeroVector;
	float Intensity = 0.0f;
	bool bDirectional = false;
	FVector Dir = FVector(0, 0, -1);
};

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
	bool bTakeOverEngineBloom = false;
	bool bFilterGroundReflections = false;

	// ---- S1 严格筛源（R4-B2：默认 Legacy 保持不变，SelectedLens 按 CustomDepth+Stencil 严格筛选）----
	int32 SourceMode = 0;                // 0=Legacy 全屏, 1=SelectedLens 严格筛源
	int32 SourceStencilId = 200;         // 目标 CustomStencil ID（1..255）
	int32 SourceStencilMatchMode = 0;    // 0=ExactId, 1=Bitmask, 2=AnyNonZero
	int32 SourceFilterMode = 0;          // 0=R1 StrictBlockAll4, 1=R1b StrictErode3x3, 2=B1 StencilOnly
	float SourceDepthBias = 0.0f;        // 设备 Z 容差（默认 0.0 = 严格相等）
	bool bRequireCustomDepthJitterMatch = true; // 时域抗锯齿启用时要求 r.CustomDepthTemporalAAJitter != 0
	bool RequiresDepthJitter() const { return SourceFilterMode != 2 && bRequireCustomDepthJitterMatch; }

	// ---- 性能与中晕形状（R4-B3）----
	bool bFastPyramid = true;            // 4-tap 双线性 Tent 升采样 + L2..L5 5-tap 降采样
	float MidHaloStretchX = 1.0f;        // 仅中距离金字塔级（L2..L3）横向拉伸倍率（1.0=不拉伸）

	// ---- S2 泛光 ----
	bool bBloomEnabled = true;
	float BloomIntensity = 0.55f;
	float BloomThreshold = 1.2f;
	float BloomKnee = 0.65f;
	int32 BloomLevels = 6;
	FLinearColor BloomInnerTint = FLinearColor(1.0f, 1.0f, 1.0f, 1.0f);
	FLinearColor BloomOuterTint = FLinearColor(0.85f, 0.92f, 1.08f, 1.0f);
	float GlowSaturation = 1.12f;

	// ---- S3 横向光条 ----
	bool bStreakEnabled = true;
	bool bVerticalStreak = false;
	float StreakIntensity = 0.35f;
	FLinearColor StreakTint = FLinearColor(0.55f, 0.75f, 1.0f, 1.0f);
	float StreakLength = 555.0f;       // px @1080 高度标定
	float StreakThickness = 1.5f;      // px
	float StreakThresholdMul = 3.5f;   // 光条阈值 = BloomThreshold × Mul
	int32 StreakStages = 4;            // 光条级联数（性能档位 2-4）

	// ---- S5 星芒 ----
	bool bGlareEnabled = true;
	float GlareIntensity = 0.26f;
	int32 GlareDirections = 4;
	float GlareRadius = 210.0f;         // px @1080
	float GlareThresholdMul = 4.5f;

	// ---- S4 镜头光斑（光源驱动）----
	bool bFlareEnabled = false;
	float FlareIntensity = 0.6f;
	int32 GhostCount = 4;
	float GhostSpacing = 0.45f;
	float GhostDispersal = 0.8f;
	float HaloIntensity = 0.3f;
	float HaloRadius = 0.12f;

	// ---- 光源快照（≤16，LightCollector 产出）----
	TArray<FTrueGlowLight> Lights;

	// ---- 高级：bokeh 形状核 ----
	int32 BloomShapeKind = 0;        // 0=圆盘 1=六边形 2=十字（-1=关）
	float BloomShapeMix = 0.0f;
	float BloomShapeRadius = 8.0f;

	// ---- 高级：电影质感 ----
	float LensDirtIntensity = 0.0f;
	float FilmSoftIntensity = 0.0f;
	float FilmSoftRadius = 3.0f;
	float DualTintStrength = 0.0f;
	FLinearColor WarmCoreColor = FLinearColor(1.0f, 0.95f, 0.85f, 1.0f);
	FLinearColor CoolFringeColor = FLinearColor(0.8f, 0.9f, 1.15f, 1.0f);
	float ChromaticDispersion = 0.0f;

	// ---- 高级：GodRays ----
	bool bGodRays = false;
	float GodRaysIntensity = 1.0f;
	float GodRaysLength = 0.9f;
	float GodRaysDecay = 0.965f;
	float GodRaysDensity = 1.0f;
	bool bGodRaysUseOverride = false;
	FVector2D GodRaysLightPos = FVector2D(0.5f, 0.35f);

	// ---- 高级：速度线 ----
	bool bSpeedLines = false;
	float SpeedLinesIntensity = 0.6f;
	float SpeedLinesAngle = -20.0f;
	int32 SpeedLinesCount = 5;
	float SpeedLinesSpacing = 14.0f;
	float SpeedLinesLength = 520.0f;

	bool NeedsSceneLights() const
	{
		const bool bFlare = bFlareEnabled && (FlareIntensity > 0.0001f || HaloIntensity > 0.0001f);
		const bool bRays = bGodRays && GodRaysIntensity > 0.001f && !bGodRaysUseOverride;
		return bEnabled && (bFlare || bRays);
	}
};
