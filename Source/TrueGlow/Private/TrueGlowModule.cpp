// Copyright pengxiwei. All Rights Reserved.

#include "TrueGlowSettings.h"
#include "TrueGlowShaderBridge.h"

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

		UE_LOG(LogTrueGlowMain, Log, TEXT("TrueGlow v2 main module up; settings provider registered."));
	}

	virtual void ShutdownModule() override
	{
		FTrueGlowShaderBridge::SetParamsProvider(FTrueGlowShaderBridge::FParamsProvider());
	}
};

IMPLEMENT_MODULE(FTrueGlowModule, TrueGlow)
