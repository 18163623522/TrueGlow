// Copyright pengxiwei. All Rights Reserved.

#include "TrueGlowPanel.h"
#include "TrueGlowSettings.h"

#include "Framework/Docking/TabManager.h"
#include "Modules/ModuleManager.h"
#include "Widgets/Docking/SDockTab.h"

#define LOCTEXT_NAMESPACE "TrueGlowEditor"

class FTrueGlowEditorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		FGlobalTabmanager::Get()->RegisterNomadTabSpawner(
			"TrueGlow",
			FOnSpawnTab::CreateRaw(this, &FTrueGlowEditorModule::SpawnPanelTab))
			.SetDisplayName(LOCTEXT("TabTitle", "TrueGlow"))
			.SetTooltipText(LOCTEXT("TabTooltip", "TrueGlow v2 辉光面板"))
			.SetMenuType(ETabSpawnerMenuType::Enabled)
			.SetIcon(FSlateIcon(FAppStyle::GetAppStyleSetName(), "LevelEditor.Tabs.Stats"));
	}

	virtual void ShutdownModule() override
	{
		FGlobalTabmanager::Get()->UnregisterNomadTabSpawner("TrueGlow");
	}

private:
	TSharedRef<SDockTab> SpawnPanelTab(const FSpawnTabArgs& Args)
	{
		return SNew(SDockTab)
			.TabRole(ETabRole::NomadTab)
			[
				SNew(STrueGlowPanel)
			];
	}
};

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FTrueGlowEditorModule, TrueGlowEditor)
