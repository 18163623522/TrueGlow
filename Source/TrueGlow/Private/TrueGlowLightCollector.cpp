// Copyright pengxiwei. All Rights Reserved.

#include "TrueGlowLightCollector.h"

#include "Components/LightComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Engine/Engine.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/PlatformTime.h"

FTrueGlowLightCollector& FTrueGlowLightCollector::Get()
{
	static FTrueGlowLightCollector Instance;
	return Instance;
}

void FTrueGlowLightCollector::Tick(float DeltaSeconds)
{
	FTrueGlowLightCollector& C = Get();
	const double Now = FPlatformTime::Seconds();
	if (Now < C.NextRefreshTime)
	{
		return;
	}
	C.NextRefreshTime = Now + 0.25;
	C.Refresh();
}

void FTrueGlowLightCollector::Refresh()
{
	Lights.Reset();

	if (!GEngine)
	{
		return;
	}

	TArray<FTrueGlowLight> Candidates;

	for (const FWorldContext& Ctx : GEngine->GetWorldContexts())
	{
		UWorld* World = Ctx.World();
		if (!World)
		{
			continue;
		}
		const EWorldType::Type WorldType = World->WorldType;
		if (WorldType != EWorldType::Editor && WorldType != EWorldType::Game && WorldType != EWorldType::PIE)
		{
			continue;
		}

		// UE5.8：TInlineComponentArray 只收 AActor*（世界级遍历已移除）
		for (const ULevel* Level : World->GetLevels())
		{
			if (!Level)
			{
				continue;
			}
			for (AActor* Actor : Level->Actors)
			{
				if (!Actor)
				{
					continue;
				}

				TInlineComponentArray<ULightComponent*> Components(Actor);
				for (const ULightComponent* Light : Components)
				{
					if (!Light || !Light->IsVisible() || Light->Intensity <= 0.0f)
					{
						continue;
					}

					FTrueGlowLight Out;
					Out.Intensity = Light->Intensity;

					if (const UDirectionalLightComponent* Dir = Cast<UDirectionalLightComponent>(Light))
					{
						Out.bDirectional = true;
						Out.Dir = Dir->GetComponentTransform().GetUnitAxis(EAxis::X);
					}
					else
					{
						Out.WorldPos = Light->GetComponentLocation();
					}

					Candidates.Add(Out);
				}
			}
		}
	}

	// 按强度降序，截断 16（P0 铁律 6）
	Candidates.Sort([](const FTrueGlowLight& A, const FTrueGlowLight& B) { return A.Intensity > B.Intensity; });
	const int32 Count = FMath::Min(Candidates.Num(), 16);
	Lights = TArray<FTrueGlowLight>(Candidates, Count);
}
