// Copyright pengxiwei. All Rights Reserved.

#include "TrueGlowPanel.h"

#include "TrueGlowSettings.h"
#include "TrueGlowPresets.h"
#include "TrueGlowPerfGovernor.h"

#include "DetailCategoryBuilder.h"
#include "DetailsViewArgs.h"
#include "IDetailsView.h"
#include "Modules/ModuleManager.h"
#include "PropertyEditorModule.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "HAL/IConsoleManager.h"

#define LOCTEXT_NAMESPACE "TrueGlowPanel"

void STrueGlowPanel::Construct(const FArguments& InArgs)
{
	PresetOptions =
	{
		MakeShared<FString>(TEXT("WuWa 鸣潮")),
		MakeShared<FString>(TEXT("Neon 夜景霓虹")),
		MakeShared<FString>(TEXT("Combat 战斗能量")),
		MakeShared<FString>(TEXT("Soft 柔和")),
		MakeShared<FString>(TEXT("Custom 自定义")),
	};
	CurrentPreset = PresetOptions[0];

	FPropertyEditorModule& PropertyModule =
		FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor");

	FDetailsViewArgs DetailsArgs;
	DetailsArgs.bHideSelectionTip = true;
	DetailsArgs.bShowOptions = false;
	DetailsArgs.bAllowSearch = true;
	DetailsArgs.bShowObjectLabel = false;
	DetailsArgs.bUpdatesFromSelection = false;

	DetailsView = PropertyModule.CreateDetailView(DetailsArgs);
	DetailsView->SetObject(UTrueGlowSettings::Get());

	ChildSlot
	[
		SNew(SVerticalBox)

		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(6)
		[
			MakePresetRow()
		]

		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(6, 0, 6, 4)
		[
			SNew(SButton)
			.Text(LOCTEXT("HoldCompare", "按住临时关闭（对比效果）"))
			.HAlign(HAlign_Center)
			.OnPressed(FSimpleDelegate::CreateLambda([]()
			{
				if (IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(TEXT("tg.Enable")))
				{
					CVar->Set(0);
				}
			}))
			.OnReleased(FSimpleDelegate::CreateLambda([]()
			{
				if (IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(TEXT("tg.Enable")))
				{
					CVar->Set(1);
				}
			}))
		]

		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(6, 0, 6, 4)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.VAlign(VAlign_Center)
			[
				SAssignNew(SourceStatusTextBlock, STextBlock)
				.Text(LOCTEXT("SourceInit", "筛源: ..."))
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SAssignNew(FixCustomDepthButton, SButton)
				.Text(LOCTEXT("FixCustomDepth", "启用 CustomDepth+Stencil (r.CustomDepth=3)"))
				.Visibility(EVisibility::Collapsed)
				.OnClicked_Lambda([this]()
				{
					if (IConsoleVariable* CVarCD = IConsoleManager::Get().FindConsoleVariable(TEXT("r.CustomDepth")))
					{
						CVarCD->Set(3, ECVF_SetByConsole);
					}
					if (IConsoleVariable* CVarJitter = IConsoleManager::Get().FindConsoleVariable(TEXT("r.CustomDepthTemporalAAJitter")))
					{
						CVarJitter->Set(1, ECVF_SetByConsole);
					}
					RefreshTierStatus();
					return FReply::Handled();
				})
			]
		]

		+ SVerticalBox::Slot()
		.FillHeight(1.0f)
		.Padding(4)
		[
			SNew(SScrollBox)
			+ SScrollBox::Slot()
			[
				DetailsView.ToSharedRef()
			]
		]
	];

	// 档位状态 0.5s 刷新
	RegisterActiveTimer(0.5f, FWidgetActiveTimerDelegate::CreateLambda(
		[this](double, float) -> EActiveTimerReturnType
		{
			RefreshTierStatus();
			return EActiveTimerReturnType::Continue;
		}));
	RefreshTierStatus();
}

TSharedRef<SWidget> STrueGlowPanel::MakePresetRow()
{
	return SNew(SHorizontalBox)

		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		[
			SNew(STextBlock)
			.Text(LOCTEXT("Title", "TrueGlow v2"))
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 12))
		]

		+ SHorizontalBox::Slot()
		.FillWidth(1.0f)
		.Padding(12, 0)
		[
			SAssignNew(PresetCombo, SComboBox<TSharedPtr<FString>>)
			.OptionsSource(&PresetOptions)
			.OnGenerateWidget(this, &STrueGlowPanel::OnGeneratePresetCombo)
			.OnSelectionChanged(this, &STrueGlowPanel::OnPresetSelected)
			[
				SNew(STextBlock)
				.Text_Lambda([this]()
				{
					return FText::FromString(CurrentPreset.IsValid() ? *CurrentPreset : FString(TEXT("选择预设")));
				})
			]
		]

		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		.Padding(0, 0, 12, 0)
		[
			SAssignNew(TierTextBlock, STextBlock)
			.Text(LOCTEXT("TierInit", "档位: ..."))
		]

		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		[
			SNew(SCheckBox)
			.IsChecked_Lambda([]()
			{
				return UTrueGlowSettings::Get()->bEnabled ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
			})
			.OnCheckStateChanged_Lambda([](ECheckBoxState NewState)
			{
				UTrueGlowSettings* S = UTrueGlowSettings::Get();
				S->bEnabled = (NewState == ECheckBoxState::Checked);
				S->SaveConfig();
			})
			[
				SNew(STextBlock).Text(LOCTEXT("Enable", "启用"))
			]
		];
}

TSharedRef<SWidget> STrueGlowPanel::OnGeneratePresetCombo(TSharedPtr<FString> Item) const
{
	return SNew(STextBlock).Text(FText::FromString(*Item));
}

void STrueGlowPanel::OnPresetSelected(TSharedPtr<FString> Item, ESelectInfo::Type SelectInfo)
{
	if (!Item.IsValid())
	{
		return;
	}
	CurrentPreset = Item;

	// 解析前缀（"WuWa 鸣潮" → "WuWa"）
	const int32 SpaceIdx = Item->Find(TEXT(" "));
	const FString Key = SpaceIdx > 0 ? Item->Left(SpaceIdx) : *Item;
	if (Key == TEXT("Custom"))
	{
		RefreshDetails();
		return;
	}

	UTrueGlowSettings* S = UTrueGlowSettings::Get();
	if (TrueGlowPresets::ApplyByName(Key, *S))
	{
		const UEnum* Enum = StaticEnum<ETrueGlowPreset>();
		if (Enum)
		{
			const int32 Value = Enum->GetValueByNameString(Key);
			if (Value != INDEX_NONE)
			{
				S->Preset = static_cast<ETrueGlowPreset>(Value);
			}
		}
		S->SaveConfig();
	}
	RefreshDetails();
}

void STrueGlowPanel::RefreshTierStatus()
{
	if (TierTextBlock.IsValid())
	{
		const ETGTier Tier = FTrueGlowPerfGovernor::GetCurrentTier();
		static const TCHAR* Names[] = { TEXT("Minimal"), TEXT("Fast"), TEXT("Medium"), TEXT("High"), TEXT("Ultra") };
		TierTextBlock->SetText(FText::FromString(
			FString::Printf(TEXT("档位: %s（%s）"), Names[int32(Tier)], *FTrueGlowPerfGovernor::GetLastReason())));
	}

	if (SourceStatusTextBlock.IsValid())
	{
		const UTrueGlowSettings* S = UTrueGlowSettings::Get();
		const auto* CVarCD = IConsoleManager::Get().FindConsoleVariable(TEXT("r.CustomDepth"));
		const auto* CVarJitter = IConsoleManager::Get().FindConsoleVariable(TEXT("r.CustomDepthTemporalAAJitter"));
		const int32 CD = CVarCD ? CVarCD->GetInt() : 0;
		const int32 Jitter = CVarJitter ? CVarJitter->GetInt() : 1;

		if (S->SourceMode == ETrueGlowSourceMode::SelectedLens)
		{
			const bool bNeedFix = (CD != 3) || (S->bRequireCustomDepthJitterMatch && Jitter == 0);
			if (bNeedFix)
			{
				SourceStatusTextBlock->SetText(FText::FromString(FString::Printf(
					TEXT("筛源: SelectedLens (Stencil=%d) — 警告: r.CustomDepth=%d, Jitter=%d（已严闭零辉光）"),
					S->SourceStencilId, CD, Jitter)));
			}
			else
			{
				SourceStatusTextBlock->SetText(FText::FromString(FString::Printf(
					TEXT("筛源: SelectedLens 严格模式 (Stencil=%d, Bias=%.4g) — 就绪"),
					S->SourceStencilId, S->SourceDepthBias)));
			}
			if (FixCustomDepthButton.IsValid())
			{
				FixCustomDepthButton->SetVisibility(bNeedFix ? EVisibility::Visible : EVisibility::Collapsed);
			}
		}
		else
		{
			SourceStatusTextBlock->SetText(LOCTEXT("SourceLegacy", "筛源: Legacy 全屏模式"));
			if (FixCustomDepthButton.IsValid())
			{
				FixCustomDepthButton->SetVisibility(EVisibility::Collapsed);
			}
		}
	}
}

void STrueGlowPanel::RefreshDetails()
{
	if (DetailsView.IsValid())
	{
		DetailsView->SetObject(UTrueGlowSettings::Get(), true);
	}
}

#undef LOCTEXT_NAMESPACE
