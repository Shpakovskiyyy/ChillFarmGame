#include "CropRipeness.h"

ECropRipeness CropRipeness::GetStage(int32 InDaysSinceRipe, const FCropRipenessWindows& InWindows)
{
	if (InDaysSinceRipe < InWindows.RipeDays) return ECropRipeness::Ripe;
	if (InDaysSinceRipe < InWindows.RipeDays + InWindows.OverripeDays) return ECropRipeness::Overripe;
	if (InDaysSinceRipe < InWindows.RipeDays + InWindows.OverripeDays + InWindows.RottenDays) return ECropRipeness::Rotten;
	return ECropRipeness::Fallen;
}

int32 CropRipeness::GetHarvestYield(ECropRipeness InStage, int32 InBaseYield)
{
	switch (InStage)
	{
		case ECropRipeness::Ripe:
			return FMath::Max(0, InBaseYield);
		case ECropRipeness::Overripe:
			return FMath::Max(0, (InBaseYield + 1) / 2);
		default:
			return 0;
	}
}
