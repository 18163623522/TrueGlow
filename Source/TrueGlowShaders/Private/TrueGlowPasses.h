// Copyright pengxiwei. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GlobalShader.h"
#include "ScreenPass.h"
#include "Shader.h"

/**
 * TrueGlow v2 全局 shader 声明（一段一 class）。
 * 本头文件只允许被 TrueGlowViewExtension.cpp 包含（IMPLEMENT_GLOBAL_SHADER 单 TU 约束）。
 * USF 参数名与 SHADER_PARAMETER 必须一一对应（含 SCREEN_PASS_TEXTURE_VIEWPORT 宏展开）。
 */

// ---------------------------------------------------------------------------
// S1 亮部提取（TG_BrightPass.usf）
BEGIN_SHADER_PARAMETER_STRUCT(FTGBrightPassParameters, )
	SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Input)
	SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Output)
	SHADER_PARAMETER(FVector4f, InputUVScaleBias)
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
// S2a 金字塔降采样（TG_BloomDownsample.usf）
BEGIN_SHADER_PARAMETER_STRUCT(FTGBloomDownsampleParameters, )
	SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Input)
	SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Output)
	SHADER_PARAMETER_RDG_TEXTURE(Texture2D, InputTexture)
	SHADER_PARAMETER_SAMPLER(SamplerState, InputSampler)
	RENDER_TARGET_BINDING_SLOTS()
END_SHADER_PARAMETER_STRUCT()

class FTGBloomDownsamplePS : public FGlobalShader
{
public:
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
	RENDER_TARGET_BINDING_SLOTS()
END_SHADER_PARAMETER_STRUCT()

class FTGBloomUpsamplePS : public FGlobalShader
{
public:
	using FParameters = FTGBloomUpsampleParameters;
	DECLARE_GLOBAL_SHADER(FTGBloomUpsamplePS);
	SHADER_USE_PARAMETER_STRUCT(FTGBloomUpsamplePS, FGlobalShader);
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
	SHADER_PARAMETER_RDG_TEXTURE(Texture2D, DebugTexture)
	SHADER_PARAMETER_SAMPLER(SamplerState, DebugSampler)
	SHADER_PARAMETER(int32, DebugStage)
	SHADER_PARAMETER(float, BloomIntensity)
	SHADER_PARAMETER(float, GlowSaturation)
	RENDER_TARGET_BINDING_SLOTS()
END_SHADER_PARAMETER_STRUCT()

class FTGCompositePS : public FGlobalShader
{
public:
	using FParameters = FTGCompositeParameters;
	DECLARE_GLOBAL_SHADER(FTGCompositePS);
	SHADER_USE_PARAMETER_STRUCT(FTGCompositePS, FGlobalShader);
};

// ---------------------------------------------------------------------------
IMPLEMENT_GLOBAL_SHADER(FTGBrightPassPS, "/Plugin/TrueGlow/Private/TG_BrightPass.usf", "MainPS", SF_Pixel);
IMPLEMENT_GLOBAL_SHADER(FTGBloomDownsamplePS, "/Plugin/TrueGlow/Private/TG_BloomDownsample.usf", "MainPS", SF_Pixel);
IMPLEMENT_GLOBAL_SHADER(FTGBloomUpsamplePS, "/Plugin/TrueGlow/Private/TG_BloomUpsample.usf", "MainPS", SF_Pixel);
IMPLEMENT_GLOBAL_SHADER(FTGCompositePS, "/Plugin/TrueGlow/Private/TG_Composite.usf", "MainPS", SF_Pixel);
