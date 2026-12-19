#include "NightReport.h"

#include "CropType.h"
#include "Milestones.h"

#define LOCTEXT_NAMESPACE "NightReport"


TArray<FText> FNightReport::GetLines() const
{
	TArray<FText> Lines;
	for (const auto& Stack : Payout.Sold)
	{
		if (!Stack.Crop) continue;
		Lines.Add(FText::Format(LOCTEXT("SoldLine", "Sold {0} x {1}: {2}g"), FText::AsNumber(Stack.Count), Stack.Crop->DisplayName,
			FText::AsNumber(UShippingSubsystem::GetSellPrice(Stack.Kind, Stack.Crop) * Stack.Count)));
	}
	Lines.Add(Payout.Sold.IsEmpty() ? LOCTEXT("NothingSold", "Nothing was shipped") : FText::Format(LOCTEXT("Earned", "Earned {0}g"), FText::AsNumber(Payout.Total)));

	const int32 Reached = Milestones::GetReached(TotalEarned);
	for (int32 Milestone = Reached - NewMilestones + 1; Milestone <= Reached; ++Milestone)
	{
		Lines.Add(FText::Format(LOCTEXT("Milestone", "Milestone: {0}g earned in all!"), FText::AsNumber(Milestones::GetThreshold(Milestone))));
	}
	return Lines;
}

#undef LOCTEXT_NAMESPACE
