// Copyright pengxiwei. All Rights Reserved.

#include "TrueGlowSettings.h"
#include "TrueGlowShaderBridge.h"
#include "TrueGlowLightCollector.h"
#include "TrueGlowPerfGovernor.h"
#include "TrueGlowPresets.h"

#include "HAL/IConsoleManager.h"

#include "Containers/Ticker.h"
#include "Modules/ModuleManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogTrueGlowMain, Log, All);

/**
 * TrueGlow v2 主模块（Default 相位）：注册 Settings provider，
 * 渲染线程扩展每帧经桥读最新参数（改面板即生效）。
 * M3 起挂光源收集器 Tick；M4 起挂性能管家。
 */
class FTrueGlowModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		FTrueGlowShaderBridge::SetParamsProvider([]()
		{
			return UTrueGlowSettings::Get()->BuildParams();
		});

		// 接管引擎泛光：记录原值，插件卸载时还原
		IConsoleVariable* EngineBloom = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Bloom.Enable"));
		if (EngineBloom)
		{
			SavedEngineBloom = EngineBloom->GetInt();
			if (UTrueGlowSettings::Get()->bEnabled && UTrueGlowSettings::Get()->bTakeOverEngineBloom)
			{
				EngineBloom->Set(0);
			}
		}

		TickerHandle = FTSTicker::GetCoreTicker().AddTicker(
			TEXT("TrueGlowLightCollector"), 0.0f,
			[](float DeltaTime)
			{
				FTrueGlowLightCollector::Tick(DeltaTime);
				FTrueGlowPerfGovernor::Tick(DeltaTime);
				return true;
			});

		UE_LOG(LogTrueGlowMain, Log, TEXT("TrueGlow v2 main module up; settings provider registered."));
	}

	virtual void ShutdownModule() override
	{
		// 还原引擎泛光开关
		if (IConsoleVariable* EngineBloom = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Bloom.Enable")))
		{
			EngineBloom->Set(SavedEngineBloom);
		}

		if (TickerHandle.IsValid())
		{
			FTSTicker::GetCoreTicker().RemoveTicker(TickerHandle);
			TickerHandle.Reset();
		}
		FTrueGlowShaderBridge::SetParamsProvider(FTrueGlowShaderBridge::FParamsProvider());
	}

private:
	FTSTicker::FDelegateHandle TickerHandle;
	int32 SavedEngineBloom = 1;
};

// 控制台：应用预设
static FAutoConsoleCommand GTGApplyPreset(
	TEXT("tg.ApplyPreset"),
	TEXT("tg.ApplyPreset <WuWa|Neon|Combat|Soft> — apply preset, persist."),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		if (Args.Num() >= 1)
		{
			UTrueGlowSettings* S = UTrueGlowSettings::Get();
			if (TrueGlowPresets::ApplyByName(Args[0], *S))
			{
				const UEnum* Enum = StaticEnum<ETrueGlowPreset>();
				const FString Name = Enum ? Enum->GetNameStringByValue(int64(Enum->GetValueByNameString(Args[0]))) : FString();
				S->Preset = Enum && Enum->GetValueByNameString(Args[0]) != INDEX_NONE
					? static_cast<ETrueGlowPreset>(Enum->GetValueByNameString(Args[0])) : ETrueGlowPreset::Custom;
				S->SaveConfig();
				UE_LOG(LogTrueGlowMain, Log, TEXT("TrueGlow preset '%s' applied."), *Args[0]);
				return;
			}
		}
		UE_LOG(LogTrueGlowMain, Warning, TEXT("Usage: tg.ApplyPreset <WuWa|Neon|Combat|Soft>"));
	}));

IMPLEMENT_MODULE(FTrueGlowModule, TrueGlow)
