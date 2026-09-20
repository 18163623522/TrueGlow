// Copyright pengxiwei. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "TrueGlowTypes.h"

/**
 * 参数桥：TrueGlow(runtime, Default 相位) 注册 Provider，
 * TrueGlowShaders(PostConfigInit 相位) 的视图扩展每帧取快照。
 * 延迟绑定避免了模块加载顺序依赖（v1 验证过的模式）。
 */
class TRUEGLOWSHADERS_API FTrueGlowShaderBridge
{
public:
	using FParamsProvider = TFunction<FTrueGlowParams()>;

	static void SetParamsProvider(FParamsProvider InProvider);
	static FTrueGlowParams GetParamsSnapshot();
};
