// Copyright pengxiwei. All Rights Reserved.

#include "TrueGlowCVars.h"
#include "TrueGlowShaderBridge.h"

#include "HAL/IConsoleManager.h"
#include "Modules/ModuleManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogTrueGlow, Log, All);

// ---------------------------------------------------------------------------
// CVar 定义（声明见 Public/TrueGlowCVars.h；负值 = 不覆盖面板）
TAutoConsoleVariable<int32> GCVarTGEnable(
	TEXT("tg.Enable"), 1,
	TEXT("TrueGlow v2 master switch. 0 = passthrough (zero cost)."),
	ECVF_Default);

TAutoConsoleVariable<int32> GCVarTGDebugStage(
	TEXT("tg.Debug.Stage"), 0,
	TEXT("0=off. 1=Bright 2=Bloom 3=Streak 4=Flare 5=Glare 6=Combined glow — draws that stage's texture to screen."),
	ECVF_Default);

TAutoConsoleVariable<int32> GCVarTGTier(
	TEXT("tg.Tier"), -1,
	TEXT("-1=auto (perf governor). 0..4 = manual Minimal/Fast/Medium/High/Ultra."),
	ECVF_Default);

TAutoConsoleVariable<float> GCVarTGBloomIntensity(
	TEXT("tg.Bloom.Intensity"), -1.0f,
	TEXT(">= 0 overrides BloomIntensity from settings."),
	ECVF_Default);

TAutoConsoleVariable<float> GCVarTGBloomThreshold(
	TEXT("tg.Bloom.Threshold"), -1.0f,
	TEXT(">= 0 overrides BloomThreshold from settings."),
	ECVF_Default);

TAutoConsoleVariable<int32> GCVarTGBloomLevels(
	TEXT("tg.Bloom.Levels"), -1,
	TEXT(">= 1 overrides BloomLevels from settings (1..6)."),
	ECVF_Default);

TAutoConsoleVariable<float> GCVarTGFlareIntensity(
	TEXT("tg.Flare.Intensity"), -1.0f,
	TEXT(">= 0 overrides FlareIntensity from settings."),
	ECVF_Default);

namespace TrueGlowCVars
{
	bool IsEnabled() { return GCVarTGEnable.GetValueOnGameThread() != 0; }
	int32 GetDebugStage() { return GCVarTGDebugStage.GetValueOnGameThread(); }
	int32 GetDebugStage_RenderThread() { return GCVarTGDebugStage.GetValueOnRenderThread(); }
	int32 GetTierOverride() { return GCVarTGTier.GetValueOnGameThread(); }
	float BloomIntensityOverride() { return GCVarTGBloomIntensity.GetValueOnGameThread(); }
	float BloomThresholdOverride() { return GCVarTGBloomThreshold.GetValueOnGameThread(); }
	int32 BloomLevelsOverride() { return GCVarTGBloomLevels.GetValueOnGameThread(); }
	float FlareIntensityOverride() { return GCVarTGFlareIntensity.GetValueOnGameThread(); }
}

// ---------------------------------------------------------------------------
// 参数桥实现（v1 验证模式：provider 延迟绑定 + 临界区快照）
namespace
{
	FCriticalSection GProviderCS;
	FTrueGlowShaderBridge::FParamsProvider GParamsProvider;
}

void FTrueGlowShaderBridge::SetParamsProvider(FParamsProvider InProvider)
{
	FScopeLock Lock(&GProviderCS);
	GParamsProvider = MoveTemp(InProvider);
}

FTrueGlowParams FTrueGlowShaderBridge::GetParamsSnapshot()
{
	FScopeLock Lock(&GProviderCS);
	return GParamsProvider ? GParamsProvider() : FTrueGlowParams();
}
