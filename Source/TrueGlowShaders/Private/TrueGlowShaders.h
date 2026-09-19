// Copyright pengxiwei. All Rights Reserved.

// TrueGlow 的 7 个全局像素着色器声明。
// 仅被 TrueGlowViewExtension.cpp include 一次（IMPLEMENT_GLOBAL_SHADER 要求单翻译单元）。

#pragma once

#include "CoreMinimal.h"
#include "GlobalShader.h"
#include "ScreenPass.h" // FScreenPassTextureViewportParameters

// 临时二分开关已定位根因（模块必须 PostConfigInit 加载，早于 InitializeShaderTypes）
#define KG_SHADERS_ENABLED 1

#if KG_SHADERS_ENABLED

// ---------------------------------------------------------------------------
// 1) BrightPass + 降到 1/2 分辨率：4 tap，每 tap 先做软阈值再平均（保尖峰能量）
class FTrueGlowBrightDownsamplePS : public FGlobalShader
{
public:
	DECLARE_GLOBAL_SHADER(FTrueGlowBrightDownsamplePS);
	SHADER_USE_PARAMETER_STRUCT(FTrueGlowBrightDownsamplePS, FGlobalShader);

	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Input)
		SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Output)
		SHADER_PARAMETER(FVector4f, InputUVScaleBias)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, InputTexture)
		SHADER_PARAMETER_SAMPLER(SamplerState, InputSampler)
		SHADER_PARAMETER(float, Threshold)
		SHADER_PARAMETER(float, Knee)
		SHADER_PARAMETER(FVector4f, Tint)
		RENDER_TARGET_BINDING_SLOTS()
	END_SHADER_PARAMETER_STRUCT()

	static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters)
	{
		return true;
	}
};

// ---------------------------------------------------------------------------
// 2) 通用 4-tap box 降采样（带 tint）
class FTrueGlowDownsamplePS : public FGlobalShader
{
public:
	DECLARE_GLOBAL_SHADER(FTrueGlowDownsamplePS);
	SHADER_USE_PARAMETER_STRUCT(FTrueGlowDownsamplePS, FGlobalShader);

	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Input)
		SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Output)
		SHADER_PARAMETER(FVector4f, InputUVScaleBias)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, InputTexture)
		SHADER_PARAMETER_SAMPLER(SamplerState, InputSampler)
		SHADER_PARAMETER(FVector4f, Tint)
		SHADER_PARAMETER(uint32, Kernel)   // 0=Box 4-tap 1=COD 13-tap
		RENDER_TARGET_BINDING_SLOTS()
	END_SHADER_PARAMETER_STRUCT()

	static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters)
	{
		return true;
	}
};

// ---------------------------------------------------------------------------
// 3) 可分离高斯（H/V 由 Direction 决定）
class FTrueGlowBlurPS : public FGlobalShader
{
public:
	DECLARE_GLOBAL_SHADER(FTrueGlowBlurPS);
	SHADER_USE_PARAMETER_STRUCT(FTrueGlowBlurPS, FGlobalShader);

	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Input)
		SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Output)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, InputTexture)
		SHADER_PARAMETER_SAMPLER(SamplerState, InputSampler)
		SHADER_PARAMETER(FVector2f, Direction)
		SHADER_PARAMETER(uint32, Radius)
		SHADER_PARAMETER(float, Sigma)
		SHADER_PARAMETER(FVector2f, DirectionalScale)
		RENDER_TARGET_BINDING_SLOTS()
	END_SHADER_PARAMETER_STRUCT()

	static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters)
	{
		return true;
	}
};

// ---------------------------------------------------------------------------
// 4) 9-tap tent 升采样并叠加：Out = High + Tent9(Low) * Weight
class FTrueGlowTentUpsampleAddPS : public FGlobalShader
{
public:
	DECLARE_GLOBAL_SHADER(FTrueGlowTentUpsampleAddPS);
	SHADER_USE_PARAMETER_STRUCT(FTrueGlowTentUpsampleAddPS, FGlobalShader);

	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Input)
		SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Output)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, InputTexture)
		SHADER_PARAMETER_SAMPLER(SamplerState, InputSampler)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, HighTexture)
		SHADER_PARAMETER_SAMPLER(SamplerState, HighSampler)
		SHADER_PARAMETER(FVector4f, Weight)
		SHADER_PARAMETER(uint32, Method)   // 0=Tent+Weight 1=Scatter 高斯
		SHADER_PARAMETER(float, Radius)    // Scatter 模式 9-tap 高斯半径
		SHADER_PARAMETER(float, Scatter)   // Scatter 模式逐层累积系数
		RENDER_TARGET_BINDING_SLOTS()
	END_SHADER_PARAMETER_STRUCT()

	static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters)
	{
		return true;
	}
};

// ---------------------------------------------------------------------------
// 5) Streak：对称 exp 衰减方向模糊（横向拉光条 / 纵向加粗）
class FTrueGlowStreakPS : public FGlobalShader
{
public:
	DECLARE_GLOBAL_SHADER(FTrueGlowStreakPS);
	SHADER_USE_PARAMETER_STRUCT(FTrueGlowStreakPS, FGlobalShader);

	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Input)
		SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Output)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, InputTexture)
		SHADER_PARAMETER_SAMPLER(SamplerState, InputSampler)
		SHADER_PARAMETER(FVector2f, Direction)
		SHADER_PARAMETER(float, StepPixels)
		SHADER_PARAMETER(uint32, Taps)
		SHADER_PARAMETER(float, Attenuation)
		RENDER_TARGET_BINDING_SLOTS()
	END_SHADER_PARAMETER_STRUCT()

	static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters)
	{
		return true;
	}
};

// ---------------------------------------------------------------------------
// 6) Glare：多方向双半径星芒
class FTrueGlowGlarePS : public FGlobalShader
{
public:
	DECLARE_GLOBAL_SHADER(FTrueGlowGlarePS);
	SHADER_USE_PARAMETER_STRUCT(FTrueGlowGlarePS, FGlobalShader);

	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Input)
		SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Output)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, InputTexture)
		SHADER_PARAMETER_SAMPLER(SamplerState, InputSampler)
		SHADER_PARAMETER(float, Radius1Pixels)
		SHADER_PARAMETER(float, Radius2Pixels)
		SHADER_PARAMETER(uint32, TapsPerDirection)
		SHADER_PARAMETER(uint32, DirectionCount)
		RENDER_TARGET_BINDING_SLOTS()
	END_SHADER_PARAMETER_STRUCT()

	static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters)
	{
		return true;
	}
};

// ---------------------------------------------------------------------------
// 7) 全分辨率合成：Scene + Bloom*mul + Streak*mul + Glare*mul
class FTrueGlowCompositePS : public FGlobalShader
{
public:
	DECLARE_GLOBAL_SHADER(FTrueGlowCompositePS);
	SHADER_USE_PARAMETER_STRUCT(FTrueGlowCompositePS, FGlobalShader);

	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Scene)
		SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Output)
		SHADER_PARAMETER(FVector4f, SceneUVScaleBias)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, SceneTexture)
		SHADER_PARAMETER_SAMPLER(SamplerState, SceneSampler)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, BloomTexture)
		SHADER_PARAMETER_SAMPLER(SamplerState, BloomSampler)
		SHADER_PARAMETER(FVector4f, BloomMul)
		SHADER_PARAMETER(FVector2f, StreakDualLineSepUV)
		SHADER_PARAMETER(float, StreakDualLineIntensity)
		SHADER_PARAMETER(float, BloomDispersion)
		SHADER_PARAMETER(float, FilmSoftIntensity)
		SHADER_PARAMETER(float, FilmSoftRadius)
		SHADER_PARAMETER(float, DualTintStrength)
		SHADER_PARAMETER(FVector4f, WarmCoreColor)
		SHADER_PARAMETER(FVector4f, CoolFringeColor)
		SHADER_PARAMETER(float, LensDirtIntensity)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, StreakTexture)
		SHADER_PARAMETER_SAMPLER(SamplerState, StreakSampler)
		SHADER_PARAMETER(FVector4f, StreakTint)
		SHADER_PARAMETER(float, StreakIntensity)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, StreakTexture2)
		SHADER_PARAMETER_SAMPLER(SamplerState, Streak2Sampler)
		SHADER_PARAMETER(FVector4f, Streak2Tint)
		SHADER_PARAMETER(float, Streak2Intensity)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, GlareTexture)
		SHADER_PARAMETER_SAMPLER(SamplerState, GlareSampler)
		SHADER_PARAMETER(FVector4f, GlareTint)
		SHADER_PARAMETER(float, GlareIntensity)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, FlareTexture)
		SHADER_PARAMETER_SAMPLER(SamplerState, FlareSampler)
		SHADER_PARAMETER(FVector4f, FlareTint)
		SHADER_PARAMETER(float, FlareIntensity)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, GodRaysTexture)
		SHADER_PARAMETER_SAMPLER(SamplerState, GodRaysSampler)
		SHADER_PARAMETER(FVector4f, GodRaysTint)
		SHADER_PARAMETER(float, GodRaysIntensity)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, SpeedLinesTexture)
		SHADER_PARAMETER_SAMPLER(SamplerState, SpeedLinesSampler)
		SHADER_PARAMETER(FVector4f, SpeedLinesTint)
		SHADER_PARAMETER(float, SpeedLinesIntensity)
		RENDER_TARGET_BINDING_SLOTS()
	END_SHADER_PARAMETER_STRUCT()

	static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters)
	{
		return true;
	}
};

IMPLEMENT_GLOBAL_SHADER(FTrueGlowBrightDownsamplePS, "/Plugin/TrueGlow/Private/TrueGlowBrightDownsample.usf", "MainPS", SF_Pixel);
IMPLEMENT_GLOBAL_SHADER(FTrueGlowDownsamplePS, "/Plugin/TrueGlow/Private/TrueGlowDownsample.usf", "MainPS", SF_Pixel);
IMPLEMENT_GLOBAL_SHADER(FTrueGlowBlurPS, "/Plugin/TrueGlow/Private/TrueGlowBlurGaussian.usf", "MainPS", SF_Pixel);
IMPLEMENT_GLOBAL_SHADER(FTrueGlowTentUpsampleAddPS, "/Plugin/TrueGlow/Private/TrueGlowTentUpsampleAdd.usf", "MainPS", SF_Pixel);
IMPLEMENT_GLOBAL_SHADER(FTrueGlowStreakPS, "/Plugin/TrueGlow/Private/TrueGlowStreak.usf", "MainPS", SF_Pixel);
IMPLEMENT_GLOBAL_SHADER(FTrueGlowGlarePS, "/Plugin/TrueGlow/Private/TrueGlowGlare.usf", "MainPS", SF_Pixel);
IMPLEMENT_GLOBAL_SHADER(FTrueGlowCompositePS, "/Plugin/TrueGlow/Private/TrueGlowComposite.usf", "MainPS", SF_Pixel);

// ---------------------------------------------------------------------------
// 8) Mip 级联变形光条（断层根治）：几何 tap + 按距离选 Mip0..3
class FTrueGlowStreakMipPS : public FGlobalShader
{
public:
	DECLARE_GLOBAL_SHADER(FTrueGlowStreakMipPS);
	SHADER_USE_PARAMETER_STRUCT(FTrueGlowStreakMipPS, FGlobalShader);

	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Input)
		SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Output)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, StreakMip0)
		SHADER_PARAMETER_SAMPLER(SamplerState, StreakMip0Sampler)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, StreakMip1)
		SHADER_PARAMETER_SAMPLER(SamplerState, StreakMip1Sampler)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, StreakMip2)
		SHADER_PARAMETER_SAMPLER(SamplerState, StreakMip2Sampler)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, StreakMip3)
		SHADER_PARAMETER_SAMPLER(SamplerState, StreakMip3Sampler)
		SHADER_PARAMETER(FVector2f, Direction)
		SHADER_PARAMETER(float, D0)
		SHADER_PARAMETER(float, Growth)
		SHADER_PARAMETER(uint32, Taps)
		SHADER_PARAMETER(float, Attenuation)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, AccumTexture)
		SHADER_PARAMETER_SAMPLER(SamplerState, AccumSampler)
		SHADER_PARAMETER(FVector4f, AccumMul)
		SHADER_PARAMETER(FVector4f, SelfTint)
		RENDER_TARGET_BINDING_SLOTS()
	END_SHADER_PARAMETER_STRUCT()

	static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters)
	{
		return true;
	}
};

IMPLEMENT_GLOBAL_SHADER(FTrueGlowStreakMipPS, "/Plugin/TrueGlow/Private/TrueGlowStreakMip.usf", "MainPS", SF_Pixel);

// ---------------------------------------------------------------------------
// 9) 镜头光斑：幻影 Ghost（光轴镜像链+彩虹色散） + 光环 Halo
class FTrueGlowFlarePS : public FGlobalShader
{
public:
	DECLARE_GLOBAL_SHADER(FTrueGlowFlarePS);
	SHADER_USE_PARAMETER_STRUCT(FTrueGlowFlarePS, FGlobalShader);

	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Input)
		SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Output)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, InputTexture)
		SHADER_PARAMETER_SAMPLER(SamplerState, InputSampler)
		SHADER_PARAMETER(uint32, GhostCount)
		SHADER_PARAMETER(float, GhostSpacing)
		SHADER_PARAMETER(float, GhostDispersal)
		SHADER_PARAMETER(float, GhostIntensity)
		SHADER_PARAMETER(float, HaloRadius)
		SHADER_PARAMETER(float, HaloIntensity)
		SHADER_PARAMETER(uint32, PolyIrisSides)
		SHADER_PARAMETER(float, PolyIrisRotation)
		SHADER_PARAMETER(float, PolyIrisRadius)
		SHADER_PARAMETER(float, PolyIrisIntensity)
		SHADER_PARAMETER(uint32, FanCount)
		SHADER_PARAMETER(float, FanSpread)
		SHADER_PARAMETER(float, FanRadius)
		SHADER_PARAMETER(float, FanIntensity)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, AccumTexture)
		SHADER_PARAMETER_SAMPLER(SamplerState, AccumSampler)
		SHADER_PARAMETER(float, AccumWeight)
		RENDER_TARGET_BINDING_SLOTS()
	END_SHADER_PARAMETER_STRUCT()

	static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters)
	{
		return true;
	}
};

IMPLEMENT_GLOBAL_SHADER(FTrueGlowFlarePS, "/Plugin/TrueGlow/Private/TrueGlowFlare.usf", "MainPS", SF_Pixel);

// ---------------------------------------------------------------------------
// 10) 光束 GodRays：屏幕空间径向体积光
class FTrueGlowGodRaysPS : public FGlobalShader
{
public:
	DECLARE_GLOBAL_SHADER(FTrueGlowGodRaysPS);
	SHADER_USE_PARAMETER_STRUCT(FTrueGlowGodRaysPS, FGlobalShader);

	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Input)
		SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Output)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, InputTexture)
		SHADER_PARAMETER_SAMPLER(SamplerState, InputSampler)
		SHADER_PARAMETER(FVector2f, LightPos)
		SHADER_PARAMETER(float, RayLength)
		SHADER_PARAMETER(float, Decay)
		SHADER_PARAMETER(float, Density)
		RENDER_TARGET_BINDING_SLOTS()
	END_SHADER_PARAMETER_STRUCT()

	static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters)
	{
		return true;
	}
};

IMPLEMENT_GLOBAL_SHADER(FTrueGlowGodRaysPS, "/Plugin/TrueGlow/Private/TrueGlowGodRays.usf", "MainPS", SF_Pixel);

// ---------------------------------------------------------------------------
// 11) 卷积核形状整形（bokeh 圆盘/六边形/十字）：3 环 × 8 tap 圆环采样 + 形状权函数，
//     与高斯结果按 Mix 混合（等效对亮部做形状核卷积）
class FTrueGlowShapeBlurPS : public FGlobalShader
{
public:
	DECLARE_GLOBAL_SHADER(FTrueGlowShapeBlurPS);
	SHADER_USE_PARAMETER_STRUCT(FTrueGlowShapeBlurPS, FGlobalShader);

	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Input)
		SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Output)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, InputTexture)
		SHADER_PARAMETER_SAMPLER(SamplerState, InputSampler)
		SHADER_PARAMETER(uint32, Radius)
		SHADER_PARAMETER(uint32, Shape)   // 0=圆盘 1=六边形 2=十字
		SHADER_PARAMETER(float, Mix)
		RENDER_TARGET_BINDING_SLOTS()
	END_SHADER_PARAMETER_STRUCT()

	static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters)
	{
		return true;
	}
};

IMPLEMENT_GLOBAL_SHADER(FTrueGlowShapeBlurPS, "/Plugin/TrueGlow/Private/TrueGlowShapeBlur.usf", "MainPS", SF_Pixel);

// ---------------------------------------------------------------------------
// 12) 速度线 SpeedLines：围绕亮源、任意角度的 N 条平行细线（弹道速度感）
//     单 pass 双层循环：外层平行线（源坐标垂直偏移 k·Spacing，逐条向外更短更淡），
//     内层 24 tap 几何级数 + 按距选 Mip0..3（断层根治同款）；3-tap 垂直高斯控线粗
class FTrueGlowSpeedLinesPS : public FGlobalShader
{
public:
	DECLARE_GLOBAL_SHADER(FTrueGlowSpeedLinesPS);
	SHADER_USE_PARAMETER_STRUCT(FTrueGlowSpeedLinesPS, FGlobalShader);

	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Input)
		SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Output)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, StreakMip0)
		SHADER_PARAMETER_SAMPLER(SamplerState, StreakMip0Sampler)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, StreakMip1)
		SHADER_PARAMETER_SAMPLER(SamplerState, StreakMip1Sampler)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, StreakMip2)
		SHADER_PARAMETER_SAMPLER(SamplerState, StreakMip2Sampler)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, StreakMip3)
		SHADER_PARAMETER_SAMPLER(SamplerState, StreakMip3Sampler)
		SHADER_PARAMETER(FVector2f, DirPixel)    // 像素空间单位方向（宽高比安全）
		SHADER_PARAMETER(float, D0)
		SHADER_PARAMETER(float, MaxDist)         // 中心线长度（Mip0 texel）
		SHADER_PARAMETER(uint32, Taps)
		SHADER_PARAMETER(int32, HalfCount)       // K = Count/2，k ∈ [-K, K]
		SHADER_PARAMETER(float, SpacingTexels)   // 线间距（Mip0 texel）
		SHADER_PARAMETER(float, Sigma)           // 线粗 σ（texel）
		RENDER_TARGET_BINDING_SLOTS()
	END_SHADER_PARAMETER_STRUCT()

	static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters)
	{
		return true;
	}
};

IMPLEMENT_GLOBAL_SHADER(FTrueGlowSpeedLinesPS, "/Plugin/TrueGlow/Private/TrueGlowSpeedLines.usf", "MainPS", SF_Pixel);

#endif // KG_SHADERS_ENABLED
