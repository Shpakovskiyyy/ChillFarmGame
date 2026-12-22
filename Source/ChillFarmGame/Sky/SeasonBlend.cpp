#include "SeasonBlend.h"

namespace SeasonBlend
{
	float Alpha(int32 InDayOfSeason)
	{
		// Days outside the season (0, negative, past 28) are outside the blend too.
		if (InDayOfSeason < BlendFirstDay || InDayOfSeason > DaysPerSeason) return 0.f;
		return (InDayOfSeason - BlendFirstDay + 1) * BlendStepPerDay;
	}
}
