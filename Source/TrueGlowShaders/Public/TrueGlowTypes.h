// Copyright pengxiwei. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * TrueGlow v2 渲染参数快照（POD）。
 * 游戏线程由 UTrueGlowSettings::BuildParams() 构建，经 FTrueGlowShaderBridge
 * 原子快照交给渲染线程；渲染线程只读不写。
 * M0 只含总控字段，后续里程碑按段追加（泛光 M1 / 光条星芒 M2 / 光斑 M3 …）。
 */
struct FTrueGlowParams
{
	// ---- 总控 ----
	bool bEnabled = true;
	bool bAllowSceneCapture = false;
};
