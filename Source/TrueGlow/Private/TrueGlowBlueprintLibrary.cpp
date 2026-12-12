// Copyright pengxiwei. All Rights Reserved.

#include "TrueGlowBlueprintLibrary.h"
#include "TrueGlowSettings.h"
#include "TrueGlowPresets.h"
#include "Components/PrimitiveComponent.h"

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

void UTrueGlowBlueprintLibrary::SetSourceMode(ETrueGlowSourceMode Mode)
{
	UTrueGlowSettings* S = UTrueGlowSettings::Get();
	S->SourceMode = Mode;
	S->SaveConfig();
}

void UTrueGlowBlueprintLibrary::SetSourceStencilId(int32 StencilId)
{
	UTrueGlowSettings* S = UTrueGlowSettings::Get();
	S->SourceStencilId = FMath::Clamp(StencilId, 1, 255);
	S->SaveConfig();
}

void UTrueGlowBlueprintLibrary::SetFastPyramid(bool bEnable)
{
	UTrueGlowSettings* S = UTrueGlowSettings::Get();
	S->bFastPyramid = bEnable;
	S->SaveConfig();
}

void UTrueGlowBlueprintLibrary::SetPrimitiveTrueGlowTag(UPrimitiveComponent* Component, bool bEnable, int32 StencilId)
{
	if (!Component)
	{
		return;
	}
	Component->SetRenderCustomDepth(bEnable);
	Component->SetCustomDepthStencilValue(bEnable ? FMath::Clamp(StencilId, 0, 255) : 0);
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
