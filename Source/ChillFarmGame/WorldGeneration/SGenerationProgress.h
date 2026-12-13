#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class SProgressBar;
class STextBlock;


// The generator pushes progress here, so the viewport never needs a reference to the run.
class SGenerationProgress : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SGenerationProgress) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	void SetProgress(FName InStep, float InFraction);

private:
	TSharedPtr<STextBlock> Step;
	TSharedPtr<SProgressBar> Bar;
};
