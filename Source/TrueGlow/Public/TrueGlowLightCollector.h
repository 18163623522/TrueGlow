// Copyright pengxiwei. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "TrueGlowTypes.h"

/**
 * 光源收集器（游戏线程，0.25s 节流刷新）：
 * 遍历 Editor/Game/PIE 世界的 ULightComponent，按强度取最亮 16 个。
 * P0 铁律 6：CPU 侧硬截断 16，渲染侧 [unroll] 定长循环。
 */
class TRUEGLOW_API FTrueGlowLightCollector
{
public:
	static FTrueGlowLightCollector& Get();

	/** 由需要场景灯光的渲染快照触发，按 0.25s 节流。 */
	static void Tick(float DeltaSeconds = 0.0f);

	const TArray<FTrueGlowLight>& GetCollectedLights() const { return Lights; }

private:
	void Refresh();

	TArray<FTrueGlowLight> Lights;
	double NextRefreshTime = 0.0;
};
