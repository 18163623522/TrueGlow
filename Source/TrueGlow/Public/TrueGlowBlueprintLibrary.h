// Copyright pengxiwei. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "TrueGlowSettings.h"
#include "TrueGlowBlueprintLibrary.generated.h"

class UPrimitiveComponent;

UCLASS()
class TRUEGLOW_API UTrueGlowBlueprintLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** 总开关（写 Settings 并存盘）。 */
	UFUNCTION(BlueprintCallable, Category = "TrueGlow")
	static void SetEnabled(bool bEnabled);

	/** 按名称应用预设（WuWa/Neon/Combat/Soft）并持久化。 */
	UFUNCTION(BlueprintCallable, Category = "TrueGlow")
	static bool ApplyPreset(FString PresetName);

	/** 切换筛源模式（Legacy / SelectedLens）并存盘。 */
	UFUNCTION(BlueprintCallable, Category = "TrueGlow|SourceSelection")
	static void SetSourceMode(ETrueGlowSourceMode Mode);

	/** 设置目标 CustomStencil ID（1..255）并存盘。 */
	UFUNCTION(BlueprintCallable, Category = "TrueGlow|SourceSelection")
	static void SetSourceStencilId(int32 StencilId);

	/** 开关快速金字塔优化（4-tap Tent + 5-tap L2..L5 降采样）并存盘。 */
	UFUNCTION(BlueprintCallable, Category = "TrueGlow|Perf")
	static void SetFastPyramid(bool bEnable);

	/** 为图元组件开启/关闭 TrueGlow SelectedLens 授权标记（写 CustomDepth + CustomStencilValue）。 */
	UFUNCTION(BlueprintCallable, Category = "TrueGlow|SourceSelection")
	static void SetPrimitiveTrueGlowTag(UPrimitiveComponent* Component, bool bEnable, int32 StencilId = 200);

	/** GodRays 光源屏幕位置覆盖（0-1；M6 接线）。 */
	UFUNCTION(BlueprintCallable, Category = "TrueGlow")
	static void SetGodRaysLightPos(FVector2D Pos);

	/** 渲染侧读取 GodRays 位置覆盖（M6 接线）。 */
	static bool GetGodRaysLightPosOverride(FVector2D& OutPos);
};
