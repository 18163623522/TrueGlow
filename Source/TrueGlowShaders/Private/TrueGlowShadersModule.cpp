// Copyright pengxiwei. All Rights Reserved.

#include "TrueGlowCVars.h"
#include "TrueGlowShaderBridge.h"
#include "TrueGlowViewExtension.h"

#include "Interfaces/IPluginManager.h"
#include "Misc/CoreDelegates.h"
#include "Modules/ModuleManager.h"
#include "ShaderCore.h"
#include "EngineModule.h"
#include "RendererInterface.h"

DEFINE_LOG_CATEGORY_STATIC(LogTrueGlowShaders, Log, All);

class FTrueGlowShadersModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		const TSharedPtr<IPlugin> ThisPlugin = IPluginManager::Get().FindPlugin(TEXT("TrueGlow"));
		if (ThisPlugin.IsValid())
		{
			const FString ShaderDir = FPaths::Combine(ThisPlugin->GetBaseDir(), TEXT("Shaders"));
			AddShaderSourceDirectoryMapping(TEXT("/Plugin/TrueGlow"), ShaderDir);
		}

		// PostConfigInit 加载时 GEngine 尚未创建，注册视图扩展需要它；
		// 延迟到 PostEngineInit（v1 验证过的顺序处理）。
		if (GEngine)
		{
			CreateExtension();
		}
		else
		{
			FCoreDelegates::OnPostEngineInit.AddRaw(this, &FTrueGlowShadersModule::CreateExtension);
		}
	}

	virtual void ShutdownModule() override
	{
		FCoreDelegates::OnPostEngineInit.RemoveAll(this);
		if (PostOpaqueHandle.IsValid() && FModuleManager::Get().IsModuleLoaded(TEXT("Renderer")))
		{
			GetRendererModule().RemovePostOpaqueRenderDelegate(PostOpaqueHandle);
		}
		Extension.Reset();
	}

private:
	void CreateExtension()
	{
		if (!Extension.IsValid())
		{
			Extension = FTrueGlowViewExtension::Create();
			PostOpaqueHandle = GetRendererModule().RegisterPostOpaqueRenderDelegate(
				FPostOpaqueRenderDelegate::CreateStatic(&FTrueGlowViewExtension::CaptureGroundLighting));
			UE_LOG(LogTrueGlowShaders, Log, TEXT("TrueGlow v2 shaders module up; view extension registered."));
		}
	}

	FDelegateHandle PostOpaqueHandle;
	TSharedPtr<FTrueGlowViewExtension, ESPMode::ThreadSafe> Extension;
};

IMPLEMENT_MODULE(FTrueGlowShadersModule, TrueGlowShaders)
