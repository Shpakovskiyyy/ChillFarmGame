#pragma once

#include "CoreMinimal.h"

#include "ShippingSubsystem.h"

// What the last night did to the farmer's money, for the morning summary. Not saved.
struct CHILLFARMGAME_API FNightReport
{
	FShippingPayout Payout;

	// Earned since the farm started, tonight included.
	int32 TotalEarned = 0;
	// How many earnings milestones tonight's payout reached.
	int32 NewMilestones = 0;

	// What the savings earned.
	int32 Interest = 0;

	// The summary's lines, in the order the night did them.
	TArray<FText> GetLines() const;
};
