// Copyright pengxiwei. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class UTrueGlowSettings;

/** 把某套预设值写入 Settings（不负责存盘）。TrueGlowPresets.cpp 实现。 */
namespace TrueGlowPresets
{
	TRUEGLOW_API bool ApplyByName(const FString& PresetName, UTrueGlowSettings& OutSettings);
}
