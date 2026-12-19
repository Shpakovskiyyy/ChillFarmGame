#include "SGenerationProgress.h"

#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "GenerationProgress"

void SGenerationProgress::Construct(const FArguments& InArgs)
{
	constexpr FLinearColor PanelBackground(0.025f, 0.06f, 0.05f);
	constexpr float PanelWidthSlateUnits = 360.f;
	constexpr float LabelVerticalPaddingSlateUnits = 12.f;
	constexpr int32 LabelFontSizePt = 16;
	constexpr FLinearColor ProgressFill(0.5f, 0.85f, 0.38f);

	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor(PanelBackground)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SBox)
			.WidthOverride(PanelWidthSlateUnits)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, LabelVerticalPaddingSlateUnits)
				[
					SAssignNew(Step, STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", LabelFontSizePt))
					.ColorAndOpacity(FLinearColor::White)
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SAssignNew(Bar, SProgressBar)
					.FillColorAndOpacity(ProgressFill)
				]
			]
		]
	];
}

void SGenerationProgress::SetProgress(FName InStep, float InFraction)
{
	Step->SetText(InStep.IsNone() ? LOCTEXT("Finishing", "Finishing the world")
		: FText::Format(LOCTEXT("Generating", "Generating world  ·  {0}"), FText::FromName(InStep)));
	Bar->SetPercent(TOptional<float>(InFraction));
}

#undef LOCTEXT_NAMESPACE
