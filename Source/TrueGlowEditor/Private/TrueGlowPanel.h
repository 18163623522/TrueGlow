// Copyright pengxiwei. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class IDetailsView;
class SButton;
class STextBlock;

class STrueGlowPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(STrueGlowPanel) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

private:
	friend class FTrueGlowPanelTest;
	TSharedRef<SWidget> MakePresetMenu();
	void SetAdvanced(bool bShowAdvanced);
	void RefreshStatus();

	bool bAdvanced = false;
	TSharedPtr<IDetailsView> DetailsView;
	TSharedPtr<SButton> CompareButton;
	TSharedPtr<STextBlock> TierTextBlock;
	TSharedPtr<STextBlock> SourceStatusTextBlock;
	TSharedPtr<SButton> FixCustomDepthButton;
};
