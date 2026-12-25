// Copyright pengxiwei. All Rights Reserved.

#include "TrueGlowPanel.h"

#include "TrueGlowCVars.h"
#include "TrueGlowPerfGovernor.h"
#include "TrueGlowPresets.h"
#include "TrueGlowSettings.h"

#include "DetailsViewArgs.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "HAL/IConsoleManager.h"
#include "IDetailsView.h"
#include "Modules/ModuleManager.h"
#include "PropertyEditorDelegates.h"
#include "PropertyEditorModule.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Input/SSegmentedControl.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "TrueGlowPanel"

void STrueGlowPanel::Construct(const FArguments& InArgs)
{
	FDetailsViewArgs Args;
	Args.bHideSelectionTip = true;
	Args.bShowOptions = false;
	Args.bAllowFavoriteSystem = false;
	Args.bShowObjectLabel = false;
	Args.bUpdatesFromSelection = false;
	Args.ColumnWidth = 0.55f;

	auto& PropertyModule = FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor");
	DetailsView = PropertyModule.CreateDetailView(Args);
	DetailsView->SetIsPropertyVisibleDelegate(FIsPropertyVisible::CreateSPLambda(AsShared(), [this](const FPropertyAndParent& Field)
	{
		const FProperty& Root = Field.ParentProperties.IsEmpty() ? Field.Property : *Field.ParentProperties.Last();
		const FName Name = Root.GetFName();
		return Name != GET_MEMBER_NAME_CHECKED(UTrueGlowSettings, bEnabled)
			&& Name != GET_MEMBER_NAME_CHECKED(UTrueGlowSettings, Preset)
			&& Root.HasMetaData(TEXT("TrueGlowQuick")) != bAdvanced;
	}));
	DetailsView->HideFilterArea(true);
	DetailsView->SetObject(UTrueGlowSettings::Get());
	DetailsView->OnFinishedChangingProperties().AddSPLambda(this, [this](const FPropertyChangedEvent&)
	{
		RefreshStatus();
	});

	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(8, 8, 8, 6)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SCheckBox)
				.IsChecked_Lambda([]()
				{
					return UTrueGlowSettings::Get()->bEnabled ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
				})
				.OnCheckStateChanged_Lambda([](ECheckBoxState State)
				{
					auto* S = UTrueGlowSettings::Get();
					S->bEnabled = State == ECheckBoxState::Checked;
					S->SaveConfig();
				})
				[
					SNew(STextBlock).Text(LOCTEXT("Enable", "启用"))
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1).Padding(10, 0)
			[
				SNew(SComboButton)
				.OnGetMenuContent(this, &STrueGlowPanel::MakePresetMenu)
				.ToolTipText(LOCTEXT("PresetTip", "切换预设会保留辉光范围、光条方向和附加效果。"))
				.ButtonContent()
				[
					SNew(STextBlock).Text_Lambda([]()
					{
						return StaticEnum<ETrueGlowPreset>()->GetDisplayNameTextByValue(int64(UTrueGlowSettings::Get()->Preset));
					})
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SAssignNew(CompareButton, SButton)
				.Text(LOCTEXT("Compare", "按住对比"))
				.ToolTipText(LOCTEXT("CompareTip", "按住查看关闭 TrueGlow 的画面，松开恢复。"))
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(8, 0, 8, 6)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1)
			[
				SNew(SSegmentedControl<bool>)
				.Value_Lambda([this]() { return bAdvanced; })
				.OnValueChanged(this, &STrueGlowPanel::SetAdvanced)
				+ SSegmentedControl<bool>::Slot(false).Text(LOCTEXT("Quick", "常用"))
				+ SSegmentedControl<bool>::Slot(true).Text(LOCTEXT("Advanced", "高级"))
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(12, 0, 0, 0).VAlign(VAlign_Center)
			[
				SAssignNew(TierTextBlock, STextBlock)
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(8, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
			[
				SAssignNew(SourceStatusTextBlock, STextBlock).AutoWrapText(true)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SAssignNew(FixCustomDepthButton, SButton)
				.Text(LOCTEXT("FixDepth", "本次启用"))
				.ToolTipText(LOCTEXT("FixTip", "为当前会话启用自定义深度和模板，按需同步 TAA 抖动。"))
				.OnClicked_Lambda([this]()
				{
					if (auto* Depth = IConsoleManager::Get().FindConsoleVariable(TEXT("r.CustomDepth")))
					{
						Depth->Set(3, ECVF_SetByConsole);
					}
					if (UTrueGlowSettings::Get()->BuildParams().RequiresDepthJitter())
					{
						if (auto* Jitter = IConsoleManager::Get().FindConsoleVariable(TEXT("r.CustomDepthTemporalAAJitter")))
						{
							Jitter->Set(1, ECVF_SetByConsole);
						}
					}
					RefreshStatus();
					return FReply::Handled();
				})
			]
		]
		+ SVerticalBox::Slot().FillHeight(1).Padding(4)
		[
			DetailsView.ToSharedRef()
		]
	];

	UTrueGlowSettings::Get()->PreviewBypass.Bind(CompareButton.ToSharedRef(), &SButton::IsPressed);
	RegisterActiveTimer(0.5f, FWidgetActiveTimerDelegate::CreateLambda([this](double, float)
	{
		RefreshStatus();
		return EActiveTimerReturnType::Continue;
	}));
	RefreshStatus();
}

TSharedRef<SWidget> STrueGlowPanel::MakePresetMenu()
{
	FMenuBuilder Menu(true, nullptr);
	const UEnum* Enum = StaticEnum<ETrueGlowPreset>();
	for (const auto Preset : { ETrueGlowPreset::WuWa, ETrueGlowPreset::Neon, ETrueGlowPreset::Combat,
		ETrueGlowPreset::Soft, ETrueGlowPreset::Custom })
	{
		Menu.AddMenuEntry(Enum->GetDisplayNameTextByValue(int64(Preset)), FText::GetEmpty(), FSlateIcon(),
			FUIAction(FExecuteAction::CreateSPLambda(AsShared(), [this, Preset]()
			{
				auto* S = UTrueGlowSettings::Get();
				TrueGlowPresets::ApplyByName(StaticEnum<ETrueGlowPreset>()->GetNameStringByValue(int64(Preset)), *S);
				S->SaveConfig();
				DetailsView->ForceRefresh();
			}), FCanExecuteAction(), FIsActionChecked::CreateLambda([Preset]()
			{
				return UTrueGlowSettings::Get()->Preset == Preset;
			})), NAME_None, EUserInterfaceActionType::RadioButton);
	}
	return Menu.MakeWidget();
}

void STrueGlowPanel::SetAdvanced(bool bShowAdvanced)
{
	bAdvanced = bShowAdvanced;
	DetailsView->ClearSearch();
	DetailsView->HideFilterArea(!bAdvanced);
	DetailsView->ForceRefresh();
}

void STrueGlowPanel::RefreshStatus()
{
	static const TCHAR* Names[] = { TEXT("Minimal"), TEXT("Fast"), TEXT("Medium"), TEXT("High"), TEXT("Ultra") };
	const auto Tier = FTrueGlowPerfGovernor::GetCurrentTier();
	TierTextBlock->SetText(TrueGlowCVars::IsEnabled()
		? FText::FromString(FString::Printf(TEXT("画质  %s"), Names[int32(Tier)]))
		: LOCTEXT("ConsoleOff", "控制台已禁用"));
	TierTextBlock->SetToolTipText(FText::FromString(FTrueGlowPerfGovernor::GetLastReason()));

	const FTrueGlowParams P = UTrueGlowSettings::Get()->BuildParams();
	const bool bSelected = P.SourceMode == int32(ETrueGlowSourceMode::SelectedLens);
	SourceStatusTextBlock->SetVisibility(bSelected ? EVisibility::Visible : EVisibility::Collapsed);
	FixCustomDepthButton->SetVisibility(EVisibility::Collapsed);
	if (bSelected)
	{
		const auto* Depth = IConsoleManager::Get().FindConsoleVariable(TEXT("r.CustomDepth"));
		const auto* Jitter = IConsoleManager::Get().FindConsoleVariable(TEXT("r.CustomDepthTemporalAAJitter"));
		const bool bNeedFix = !Depth || Depth->GetInt() != 3 || (P.RequiresDepthJitter() && Jitter && !Jitter->GetInt());
		SourceStatusTextBlock->SetText(bNeedFix
			? LOCTEXT("DepthHint", "请启用自定义深度与模板。")
			: LOCTEXT("StencilHint", "在目标物体上启用“渲染自定义深度通道”，并设置匹配的模板值。"));
		FixCustomDepthButton->SetVisibility(bNeedFix ? EVisibility::Visible : EVisibility::Collapsed);
	}
}

#undef LOCTEXT_NAMESPACE
