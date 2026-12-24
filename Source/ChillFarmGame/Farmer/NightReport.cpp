#include "NightReport.h"

#include "ItemRules.h"
#include "Milestones.h"

#define LOCTEXT_NAMESPACE "NightReport"


TArray<FText> FNightReport::GetLines() const
{
	TArray<FText> Lines;
	for (const auto& Sold : Payout.Sold)
	{
		Lines.Add(FText::Format(LOCTEXT("SoldLine", "Sold {0} x {1}: {2}g"), FText::AsNumber(Sold.Count), ItemRules::GetName(Sold.Item), FText::AsNumber(Sold.Gold)));
	}
	if (Payout.StreakBonus > 0) Lines.Add(FText::Format(LOCTEXT("Streak", "Shipping every day: +{0}g"), FText::AsNumber(Payout.StreakBonus)));
	if (Payout.StallBonus > 0) Lines.Add(FText::Format(LOCTEXT("Stall", "Your market stall: +{0}g"), FText::AsNumber(Payout.StallBonus)));
	Lines.Add(Payout.Sold.IsEmpty() ? LOCTEXT("NothingSold", "Nothing was shipped") : FText::Format(LOCTEXT("Earned", "Earned {0}g"), FText::AsNumber(Payout.Total)));

	if (Interest > 0) Lines.Add(FText::Format(LOCTEXT("Interest", "Savings earned {0}g"), FText::AsNumber(Interest)));
	if (TaxDue > TaxPaid)
	{
		Lines.Add(FText::Format(LOCTEXT("TaxForgiven", "Season tax: {0}g of {1}g, the rest is forgiven"), FText::AsNumber(TaxPaid), FText::AsNumber(TaxDue)));
	}
	else if (TaxPaid > 0)
	{
		Lines.Add(FText::Format(LOCTEXT("Tax", "Season tax: {0}g"), FText::AsNumber(TaxPaid)));
	}

	const int32 Reached = Milestones::GetReached(TotalEarned);
	for (int32 Milestone = Reached - NewMilestones + 1; Milestone <= Reached; ++Milestone)
	{
		Lines.Add(FText::Format(LOCTEXT("Milestone", "Milestone: {0}g earned in all!"), FText::AsNumber(Milestones::GetThreshold(Milestone))));
	}
	return Lines;
}

#undef LOCTEXT_NAMESPACE
