// Copyright pengxiwei. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * TrueGlow v2 CVar 注册表。
 * 约定：tg.* 命名空间；数值型 CVar 负值 = 不覆盖面板设置（运行时临时覆盖用）。
 */
namespace TrueGlowCVars
{
	// 总开关（与面板 bEnabled 相与）
	TRUEGLOWSHADERS_API bool IsEnabled();
	// tg.Debug.Stage：0=关，1..6=中间纹理，7=SourceMask，8=SelectedBright(最近邻)
	TRUEGLOWSHADERS_API int32 GetDebugStage();
	// 渲染线程读（管线编排用）
	TRUEGLOWSHADERS_API int32 GetDebugStage_RenderThread();
	// tg.Tier：-1=自动（性能管家），0..4 = 手动档（Minimal/Fast/Medium/High/Ultra）
	TRUEGLOWSHADERS_API int32 GetTierOverride();

	// ---- 数值覆盖（负值 = 不覆盖面板；供控制台实时调参）----
	TRUEGLOWSHADERS_API float BloomIntensityOverride();
	TRUEGLOWSHADERS_API float BloomThresholdOverride();
	TRUEGLOWSHADERS_API int32 BloomLevelsOverride();
	TRUEGLOWSHADERS_API float FlareIntensityOverride();
	TRUEGLOWSHADERS_API float BloomMidStretchXOverride();

	// ---- 筛源与性能覆盖（负值 = 不覆盖面板）----
	TRUEGLOWSHADERS_API int32 SourceModeOverride();
	TRUEGLOWSHADERS_API int32 SourceStencilIdOverride();
	TRUEGLOWSHADERS_API int32 SourceMatchModeOverride();
	TRUEGLOWSHADERS_API int32 SourceFilterModeOverride();
	TRUEGLOWSHADERS_API float SourceDepthBiasOverride();
	TRUEGLOWSHADERS_API int32 SourceRequireJitterMatchOverride();
	TRUEGLOWSHADERS_API int32 FastPyramidOverride();
}
