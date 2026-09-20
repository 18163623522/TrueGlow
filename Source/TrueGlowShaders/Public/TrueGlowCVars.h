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
	bool IsEnabled();
	// tg.Debug.Stage：0=关，1..6 = 把对应段中间纹理直接上屏（逐段调校工具）
	int32 GetDebugStage();
	// tg.Tier：-1=自动（性能管家），0..4 = 手动档（Minimal/Fast/Medium/High/Ultra）
	int32 GetTierOverride();
}
