#include "MoonPhaseName.h"

#define LOCTEXT_NAMESPACE "MoonPhaseName"

namespace MoonPhaseNames
{
	EMoonPhaseName Get(float InPhase01)
	{
		// FMath::Frac wraps any phase, also negative ones, into 0..1. Eight names per cycle; the
		// rounding keeps each name near the middle of its slice, so 0.5 lands on Full.
		const float Wrapped = FMath::Frac(InPhase01);
		const int32 Index = (FMath::FloorToInt32(Wrapped * 8.f + 0.5f) + 8) % 8;
		return static_cast<EMoonPhaseName>(Index);
	}

	FText GetText(EMoonPhaseName InPhase)
	{
		switch (InPhase)
		{
			case EMoonPhaseName::New:            return LOCTEXT("New", "new moon");
			case EMoonPhaseName::WaxingCrescent: return LOCTEXT("WaxingCrescent", "waxing crescent");
			case EMoonPhaseName::FirstQuarter:   return LOCTEXT("FirstQuarter", "first quarter");
			case EMoonPhaseName::WaxingGibbous:  return LOCTEXT("WaxingGibbous", "waxing gibbous");
			case EMoonPhaseName::Full:           return LOCTEXT("Full", "full moon");
			case EMoonPhaseName::WaningGibbous:  return LOCTEXT("WaningGibbous", "waning gibbous");
			case EMoonPhaseName::LastQuarter:    return LOCTEXT("LastQuarter", "last quarter");
			case EMoonPhaseName::WaningCrescent: return LOCTEXT("WaningCrescent", "waning crescent");
		}
		return FText::GetEmpty();
	}
}

#undef LOCTEXT_NAMESPACE
