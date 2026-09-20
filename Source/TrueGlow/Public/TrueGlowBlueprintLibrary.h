// Copyright pengxiwei. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "TrueGlowBlueprintLibrary.generated.h"

UCLASS()
class UTrueGlowBlueprintLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** 总开关（写 Settings 并存盘）。 */
	UFUNCTION(BlueprintCallable, Category = "TrueGlow")
	static void SetEnabled(bool bEnabled);

	/** 按名称应用预设（WuWa/Neon/Combat/Soft）并持久化。 */
	UFUNCTION(BlueprintCallable, Category = "TrueGlow")
	static bool ApplyPreset(FString PresetName);

	/** GodRays 光源屏幕位置覆盖（0-1；M6 接线）。 */
	UFUNCTION(BlueprintCallable, Category = "TrueGlow")
	static void SetGodRaysLightPos(FVector2D Pos);

	/** 渲染侧读取 GodRays 位置覆盖（M6 接线）。 */
	static bool GetGodRaysLightPosOverride(FVector2D& OutPos);
};
