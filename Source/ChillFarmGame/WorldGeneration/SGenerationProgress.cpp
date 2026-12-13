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
	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor(FLinearColor(0.025f, 0.06f, 0.05f))
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SBox)
			.WidthOverride(360.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 12.f)
				[
					SAssignNew(Step, STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 16))
					.ColorAndOpacity(FLinearColor::White)
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SAssignNew(Bar, SProgressBar)
					.FillColorAndOpacity(FLinearColor(0.5f, 0.85f, 0.38f))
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
