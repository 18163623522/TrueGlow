// Copyright pengxiwei. All Rights Reserved.

#include "TrueGlowShaderBridge.h"

#include "Modules/ModuleManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogTrueGlowMain, Log, All);

/**
 * TrueGlow v2 主模块（Default 相位）。
 * M1.4 起在此注册 Settings provider；M3 起挂光源收集器 Tick；M4 起挂性能管家。
 * M0 仅保证模块可加载、桥可用（provider 未注册时返回默认参数 = 插件静默直通）。
 */
class FTrueGlowModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		UE_LOG(LogTrueGlowMain, Log, TEXT("TrueGlow v2 main module up."));
	}
};

IMPLEMENT_MODULE(FTrueGlowModule, TrueGlow)
