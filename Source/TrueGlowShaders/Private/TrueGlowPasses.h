// Copyright pengxiwei. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GlobalShader.h"
#include "ScreenPass.h"
#include "Shader.h"
#include "ShaderParameterUtils.h"

/**
 * TrueGlow v2 全局 shader 声明（一段一 class）。
 * IMPLEMENT_GLOBAL_SHADER 位于 TrueGlowViewExtension.cpp（单 TU 约束），
 * 本头文件可被自动化测试（TrueGlowShaderTests.cpp）安全包含以校验全排列注册。
 */

// ---------------------------------------------------------------------------
// 从不透明光照中分离地面高亮，半透明物体绘制前执行。
class FTGGroundLightingPS : public FGlobalShader
{
public:
	DECLARE_GLOBAL_SHADER(FTGGroundLightingPS);
	SHADER_USE_PARAMETER_STRUCT(FTGGroundLightingPS, FGlobalShader);
	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_STRUCT_REF(FViewUniformShaderParameters, View)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, BaseColorTexture)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, OpaqueTexture)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, DepthTexture)
		SHADER_PARAMETER(FIntPoint, ViewMin)
		SHADER_PARAMETER(float, BrightStart)
		RENDER_TARGET_BINDING_SLOTS()
	END_SHADER_PARAMETER_STRUCT()
};

// S1 亮部提取（Legacy 全屏，TG_BrightPass.usf）
BEGIN_SHADER_PARAMETER_STRUCT(FTGBrightPassParameters, )
	SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Input)
	SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Output)
	SHADER_PARAMETER(FVector4f, InputUVScaleBias)
	SHADER_PARAMETER_RDG_TEXTURE(Texture2D, GroundTexture)
	SHADER_PARAMETER(FVector4f, GroundUVScaleBias)
	SHADER_PARAMETER(FVector2f, GroundFootprint)
	SHADER_PARAMETER_RDG_TEXTURE(Texture2D, TranslucencyTexture)
	SHADER_PARAMETER(FVector4f, TranslucencyUVScaleBias)
	SHADER_PARAMETER(FVector4f, TranslucencyUVBounds)
	SHADER_PARAMETER(uint32, bFilterGround)
	SHADER_PARAMETER_RDG_TEXTURE(Texture2D, InputTexture)
	SHADER_PARAMETER_SAMPLER(SamplerState, InputSampler)
	SHADER_PARAMETER(float, Threshold)
	SHADER_PARAMETER(float, Knee)
	RENDER_TARGET_BINDING_SLOTS()
END_SHADER_PARAMETER_STRUCT()

class FTGBrightPassPS : public FGlobalShader
{
public:
	using FParameters = FTGBrightPassParameters;
	DECLARE_GLOBAL_SHADER(FTGBrightPassPS);
	SHADER_USE_PARAMETER_STRUCT(FTGBrightPassPS, FGlobalShader);
};

// ---------------------------------------------------------------------------
// S1b 严格筛源亮部提取（SelectedLens，TG_BrightSelected.usf）
BEGIN_SHADER_PARAMETER_STRUCT(FTGBrightSelectedParameters, )
	SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Output)
	SHADER_PARAMETER_RDG_TEXTURE(Texture2D, SceneColorTexture)
	SHADER_PARAMETER_RDG_TEXTURE(Texture2D, SceneDepthTexture)
	SHADER_PARAMETER_RDG_TEXTURE(Texture2D, CustomDepthTexture)
	SHADER_PARAMETER_RDG_TEXTURE_SRV(Texture2D<uint2>, CustomStencilTexture)
	SHADER_PARAMETER(FIntPoint, ColorRectMin)
	SHADER_PARAMETER(FIntPoint, ColorRectMax)
	SHADER_PARAMETER(FIntPoint, ColorRectSize)
	SHADER_PARAMETER(FIntPoint, DepthRectMin)
	SHADER_PARAMETER(FIntPoint, DepthRectMax)
	SHADER_PARAMETER(FIntPoint, DepthRectSize)
	SHADER_PARAMETER(uint32, bDepthMatchesColor)
	SHADER_PARAMETER(uint32, StencilId)
	SHADER_PARAMETER(uint32, StencilMatchMode)
	SHADER_PARAMETER(float, DepthBias)
	SHADER_PARAMETER(float, Threshold)
	SHADER_PARAMETER(float, Knee)
	RENDER_TARGET_BINDING_SLOTS()
END_SHADER_PARAMETER_STRUCT()

class FTGBrightSelectedPS : public FGlobalShader
{
public:
	class FFilterMode : SHADER_PERMUTATION_INT("TG_SELECT_FILTER", 3);
	using FPermutationDomain = TShaderPermutationDomain<FFilterMode>;
	using FParameters = FTGBrightSelectedParameters;
	DECLARE_GLOBAL_SHADER(FTGBrightSelectedPS);
	SHADER_USE_PARAMETER_STRUCT(FTGBrightSelectedPS, FGlobalShader);
};

// ---------------------------------------------------------------------------
// S1c SourceMask 诊断视图（仅 DebugStage == 7 时派发，TG_SourceMaskDebug.usf）
BEGIN_SHADER_PARAMETER_STRUCT(FTGSourceMaskDebugParameters, )
	SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Output)
	SHADER_PARAMETER_RDG_TEXTURE(Texture2D, SceneDepthTexture)
	SHADER_PARAMETER_RDG_TEXTURE(Texture2D, CustomDepthTexture)
	SHADER_PARAMETER_RDG_TEXTURE_SRV(Texture2D<uint2>, CustomStencilTexture)
	SHADER_PARAMETER(FIntPoint, ColorRectMin)
	SHADER_PARAMETER(FIntPoint, ColorRectMax)
	SHADER_PARAMETER(FIntPoint, ColorRectSize)
	SHADER_PARAMETER(FIntPoint, DepthRectMin)
	SHADER_PARAMETER(FIntPoint, DepthRectMax)
	SHADER_PARAMETER(FIntPoint, DepthRectSize)
	SHADER_PARAMETER(uint32, bDepthMatchesColor)
	SHADER_PARAMETER(uint32, StencilId)
	SHADER_PARAMETER(uint32, StencilMatchMode)
	SHADER_PARAMETER(float, DepthBias)
	RENDER_TARGET_BINDING_SLOTS()
END_SHADER_PARAMETER_STRUCT()

class FTGSourceMaskDebugPS : public FGlobalShader
{
public:
	class FFilterMode : SHADER_PERMUTATION_INT("TG_SELECT_FILTER", 3);
	using FPermutationDomain = TShaderPermutationDomain<FFilterMode>;
	using FParameters = FTGSourceMaskDebugParameters;
	DECLARE_GLOBAL_SHADER(FTGSourceMaskDebugPS);
	SHADER_USE_PARAMETER_STRUCT(FTGSourceMaskDebugPS, FGlobalShader);
};

// ---------------------------------------------------------------------------
// S2a 金字塔降采样（TG_BloomDownsample.usf）
BEGIN_SHADER_PARAMETER_STRUCT(FTGBloomDownsampleParameters, )
	SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Input)
	SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Output)
	SHADER_PARAMETER_RDG_TEXTURE(Texture2D, InputTexture)
	SHADER_PARAMETER_SAMPLER(SamplerState, InputSampler)
	RENDER_TARGET_BINDING_SLOTS()
END_SHADER_PARAMETER_STRUCT()

class FTGLensCorePS : public FGlobalShader
{
public:
	DECLARE_GLOBAL_SHADER(FTGLensCorePS);
	SHADER_USE_PARAMETER_STRUCT(FTGLensCorePS, FGlobalShader);
	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Input)
		SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Output)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, InputTexture)
		SHADER_PARAMETER_SAMPLER(SamplerState, InputSampler)
		SHADER_PARAMETER(FVector2f, LensCuts)
		RENDER_TARGET_BINDING_SLOTS()
	END_SHADER_PARAMETER_STRUCT()
};

class FTGBloomDownsamplePS : public FGlobalShader
{
public:
	class FFastDownsample : SHADER_PERMUTATION_BOOL("TG_FAST_DOWNSAMPLE");
	using FPermutationDomain = TShaderPermutationDomain<FFastDownsample>;
	using FParameters = FTGBloomDownsampleParameters;
	DECLARE_GLOBAL_SHADER(FTGBloomDownsamplePS);
	SHADER_USE_PARAMETER_STRUCT(FTGBloomDownsamplePS, FGlobalShader);
};

// ---------------------------------------------------------------------------
// S2b 金字塔升采样合并（TG_BloomUpsample.usf）
BEGIN_SHADER_PARAMETER_STRUCT(FTGBloomUpsampleParameters, )
	SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Input)
	SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Output)
	SHADER_PARAMETER_RDG_TEXTURE(Texture2D, InputTexture)
	SHADER_PARAMETER_SAMPLER(SamplerState, InputSampler)
	SHADER_PARAMETER_RDG_TEXTURE(Texture2D, HighTexture)
	SHADER_PARAMETER_SAMPLER(SamplerState, HighSampler)
	SHADER_PARAMETER(FVector4f, Tint)
	SHADER_PARAMETER(float, Weight)
	SHADER_PARAMETER(FVector2f, SampleScale)
	RENDER_TARGET_BINDING_SLOTS()
END_SHADER_PARAMETER_STRUCT()

class FTGBloomUpsamplePS : public FGlobalShader
{
public:
	class FFastUpsample : SHADER_PERMUTATION_BOOL("TG_FAST_UPSAMPLE");
	using FPermutationDomain = TShaderPermutationDomain<FFastUpsample>;
	using FParameters = FTGBloomUpsampleParameters;
	DECLARE_GLOBAL_SHADER(FTGBloomUpsamplePS);
	SHADER_USE_PARAMETER_STRUCT(FTGBloomUpsamplePS, FGlobalShader);
};

// ---------------------------------------------------------------------------
// S4 镜头光斑（TG_Flare.usf）
BEGIN_SHADER_PARAMETER_STRUCT(FTGFlareParameters, )
	SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Input)
	SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Output)
	SHADER_PARAMETER_RDG_TEXTURE(Texture2D, OcclusionTexture)
	SHADER_PARAMETER_SAMPLER(SamplerState, OcclusionSampler)
	SHADER_PARAMETER_ARRAY(FVector4f, LightScreen, [16])
	SHADER_PARAMETER(int32, LightCount)
	SHADER_PARAMETER(float, GhostIntensity)
	SHADER_PARAMETER(float, GhostSpacing)
	SHADER_PARAMETER(float, GhostDispersal)
	SHADER_PARAMETER(uint32, GhostCount)
	SHADER_PARAMETER(float, HaloIntensity)
	SHADER_PARAMETER(float, HaloRadius)
	RENDER_TARGET_BINDING_SLOTS()
END_SHADER_PARAMETER_STRUCT()

class FTGFlarePS : public FGlobalShader
{
public:
	using FParameters = FTGFlareParameters;
	DECLARE_GLOBAL_SHADER(FTGFlarePS);
	SHADER_USE_PARAMETER_STRUCT(FTGFlarePS, FGlobalShader);
};

// ---------------------------------------------------------------------------
// S6 合成（TG_Composite.usf）
BEGIN_SHADER_PARAMETER_STRUCT(FTGCompositeParameters, )
	SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Scene)
	SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Output)
	SHADER_PARAMETER(FVector4f, SceneUVScaleBias)
	SHADER_PARAMETER_RDG_TEXTURE(Texture2D, SceneTexture)
	SHADER_PARAMETER_SAMPLER(SamplerState, SceneSampler)
	SHADER_PARAMETER_RDG_TEXTURE(Texture2D, BloomTexture)
	SHADER_PARAMETER_SAMPLER(SamplerState, BloomSampler)
	SHADER_PARAMETER_RDG_TEXTURE(Texture2D, StreakTexture)
	SHADER_PARAMETER_SAMPLER(SamplerState, StreakSampler)
	SHADER_PARAMETER(float, StreakIntensity)
	SHADER_PARAMETER_RDG_TEXTURE(Texture2D, GlareTexture)
	SHADER_PARAMETER_SAMPLER(SamplerState, GlareSampler)
	SHADER_PARAMETER(float, GlareIntensity)
	SHADER_PARAMETER_RDG_TEXTURE(Texture2D, FlareTexture)
	SHADER_PARAMETER_SAMPLER(SamplerState, FlareSampler)
	SHADER_PARAMETER(float, FlareIntensity)
	SHADER_PARAMETER_RDG_TEXTURE(Texture2D, GodRaysTexture)
	SHADER_PARAMETER_SAMPLER(SamplerState, GodRaysSampler)
	SHADER_PARAMETER(float, GodRaysIntensity)
	SHADER_PARAMETER_RDG_TEXTURE(Texture2D, SpeedLinesTexture)
	SHADER_PARAMETER_SAMPLER(SamplerState, SpeedLinesSampler)
	SHADER_PARAMETER(float, SpeedLinesIntensity)
	SHADER_PARAMETER_RDG_TEXTURE(Texture2D, FilmSoftTexture)
	SHADER_PARAMETER_SAMPLER(SamplerState, FilmSoftSampler)
	SHADER_PARAMETER(float, LensDirtIntensity)
	SHADER_PARAMETER(float, FilmSoftIntensity)
	SHADER_PARAMETER(float, DualTintStrength)
	SHADER_PARAMETER(FVector4f, WarmCoreColor)
	SHADER_PARAMETER(FVector4f, CoolFringeColor)
	SHADER_PARAMETER(float, BloomDispersion)
	SHADER_PARAMETER_RDG_TEXTURE(Texture2D, DebugTexture)
	SHADER_PARAMETER_SAMPLER(SamplerState, DebugSampler)
	SHADER_PARAMETER_SAMPLER(SamplerState, DebugPointSampler)
	SHADER_PARAMETER(int32, DebugStage)
	SHADER_PARAMETER(float, BloomIntensity)
	SHADER_PARAMETER(float, GlowSaturation)
	RENDER_TARGET_BINDING_SLOTS()
END_SHADER_PARAMETER_STRUCT()

class FTGCompositePS : public FGlobalShader
{
public:
	class FUseAuxChannels : SHADER_PERMUTATION_BOOL("TG_USE_AUX_CHANNELS");
	class FUseCinematicFx : SHADER_PERMUTATION_BOOL("TG_USE_CINEMATIC_FX");
	class FUseDebugView : SHADER_PERMUTATION_BOOL("TG_USE_DEBUG_VIEW");
	using FPermutationDomain = TShaderPermutationDomain<FUseAuxChannels, FUseCinematicFx, FUseDebugView>;
	using FParameters = FTGCompositeParameters;
	DECLARE_GLOBAL_SHADER(FTGCompositePS);
	SHADER_USE_PARAMETER_STRUCT(FTGCompositePS, FGlobalShader);
};

// ---------------------------------------------------------------------------
// S3 横向光条级联（TG_Streak.usf）
BEGIN_SHADER_PARAMETER_STRUCT(FTGStreakParameters, )
	SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Input)
	SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Output)
	SHADER_PARAMETER_RDG_TEXTURE(Texture2D, InputTexture)
	SHADER_PARAMETER_SAMPLER(SamplerState, InputSampler)
	SHADER_PARAMETER(FVector4f, Tint)
	SHADER_PARAMETER(FVector2f, SampleStep)
	SHADER_PARAMETER(float, HalfWidth)
	SHADER_PARAMETER(uint32, Stage)
	RENDER_TARGET_BINDING_SLOTS()
END_SHADER_PARAMETER_STRUCT()

class FTGStreakPS : public FGlobalShader
{
public:
	using FParameters = FTGStreakParameters;
	DECLARE_GLOBAL_SHADER(FTGStreakPS);
	SHADER_USE_PARAMETER_STRUCT(FTGStreakPS, FGlobalShader);
};

// ---------------------------------------------------------------------------
// S5 星芒（TG_Glare.usf）
BEGIN_SHADER_PARAMETER_STRUCT(FTGGlareParameters, )
	SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Input)
	SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Output)
	SHADER_PARAMETER_RDG_TEXTURE(Texture2D, InputTexture)
	SHADER_PARAMETER_SAMPLER(SamplerState, InputSampler)
	SHADER_PARAMETER(float, Radius)
	SHADER_PARAMETER(uint32, Directions)
	SHADER_PARAMETER(uint32, Taps)
	RENDER_TARGET_BINDING_SLOTS()
END_SHADER_PARAMETER_STRUCT()

class FTGGlarePS : public FGlobalShader
{
public:
	using FParameters = FTGGlareParameters;
	DECLARE_GLOBAL_SHADER(FTGGlarePS);
	SHADER_USE_PARAMETER_STRUCT(FTGGlarePS, FGlobalShader);
};

// ---------------------------------------------------------------------------
// 高级：bokeh 形状整形（TG_BokehShape.usf）
BEGIN_SHADER_PARAMETER_STRUCT(FTGBokehShapeParameters, )
	SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Input)
	SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Output)
	SHADER_PARAMETER_RDG_TEXTURE(Texture2D, InputTexture)
	SHADER_PARAMETER_SAMPLER(SamplerState, InputSampler)
	SHADER_PARAMETER(uint32, Radius)
	SHADER_PARAMETER(uint32, Shape)
	SHADER_PARAMETER(float, Mix)
	RENDER_TARGET_BINDING_SLOTS()
END_SHADER_PARAMETER_STRUCT()

class FTGBokehShapePS : public FGlobalShader
{
public:
	using FParameters = FTGBokehShapeParameters;
	DECLARE_GLOBAL_SHADER(FTGBokehShapePS);
	SHADER_USE_PARAMETER_STRUCT(FTGBokehShapePS, FGlobalShader);
};

// ---------------------------------------------------------------------------
// 高级：GodRays（TG_GodRays.usf）
BEGIN_SHADER_PARAMETER_STRUCT(FTGGodRaysParameters, )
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

class FTGGodRaysPS : public FGlobalShader
{
public:
	using FParameters = FTGGodRaysParameters;
	DECLARE_GLOBAL_SHADER(FTGGodRaysPS);
	SHADER_USE_PARAMETER_STRUCT(FTGGodRaysPS, FGlobalShader);
};

// ---------------------------------------------------------------------------
// 高级：速度线（TG_SpeedLines.usf，v1 算法：4 级联纹理采样）
BEGIN_SHADER_PARAMETER_STRUCT(FTGSpeedLinesParameters, )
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
	SHADER_PARAMETER(FVector2f, DirPixel)
	SHADER_PARAMETER(float, D0)
	SHADER_PARAMETER(float, MaxDist)
	SHADER_PARAMETER(uint32, Taps)
	SHADER_PARAMETER(int32, HalfCount)
	SHADER_PARAMETER(float, SpacingTexels)
	SHADER_PARAMETER(float, Sigma)
	RENDER_TARGET_BINDING_SLOTS()
END_SHADER_PARAMETER_STRUCT()

class FTGSpeedLinesPS : public FGlobalShader
{
public:
	using FParameters = FTGSpeedLinesParameters;
	DECLARE_GLOBAL_SHADER(FTGSpeedLinesPS);
	SHADER_USE_PARAMETER_STRUCT(FTGSpeedLinesPS, FGlobalShader);
};
