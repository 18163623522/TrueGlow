// Copyright pengxiwei. All Rights Reserved.

#include "TrueGlowBlueprintLibrary.h"
#include "TrueGlowSettings.h"
#include "TrueGlowPresets.h"

namespace
{
	bool bHasGodRaysPosOverride = false;
	FVector2D GodRaysPosOverride(0.5f, 0.35f);
}

void UTrueGlowBlueprintLibrary::SetEnabled(bool bEnabled)
{
	UTrueGlowSettings* S = UTrueGlowSettings::Get();
	S->bEnabled = bEnabled;
	S->SaveConfig();
}

bool UTrueGlowBlueprintLibrary::ApplyPreset(FString PresetName)
{
	UTrueGlowSettings* S = UTrueGlowSettings::Get();
	if (TrueGlowPresets::ApplyByName(PresetName, *S))
	{
		S->SaveConfig();
		return true;
	}
	return false;
}

void UTrueGlowBlueprintLibrary::SetGodRaysLightPos(FVector2D Pos)
{
	bHasGodRaysPosOverride = true;
	GodRaysPosOverride = Pos;
}

bool UTrueGlowBlueprintLibrary::GetGodRaysLightPosOverride(FVector2D& OutPos)
{
	if (!bHasGodRaysPosOverride)
	{
		return false;
	}
	OutPos = GodRaysPosOverride;
	return true;
}
