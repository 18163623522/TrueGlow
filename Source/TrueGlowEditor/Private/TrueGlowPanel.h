// Copyright pengxiwei. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "SlateFwd.h"
#include "Widgets/SCompoundWidget.h"

class IDetailsView;

/**
 * TrueGlow v2 面板：预设行 + 总开关 + 档位状态 + 按住对比 + 参数区。
 * M6 后参数区拆 基本/高级 两页（SetIsCategoryHidden 过滤"高级 Advanced"前缀）。
 */
class STrueGlowPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(STrueGlowPanel) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

private:
	TSharedRef<SWidget> MakePresetRow();
	TSharedRef<SWidget> OnGeneratePresetCombo(TSharedPtr<FString> Item) const;
	void OnPresetSelected(TSharedPtr<FString> Item, ESelectInfo::Type SelectInfo);
	void RefreshTierStatus();
	void RefreshDetails();

	TArray<TSharedPtr<FString>> PresetOptions;
	TSharedPtr<FString> CurrentPreset;
	TSharedPtr<SComboBox<TSharedPtr<FString>>> PresetCombo;
	TSharedPtr<IDetailsView> DetailsView;
	TSharedPtr<class STextBlock> TierTextBlock;
	TSharedPtr<class STextBlock> SourceStatusTextBlock;
	TSharedPtr<class SButton> FixCustomDepthButton;
};
