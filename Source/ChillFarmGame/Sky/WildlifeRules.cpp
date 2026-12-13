#include "WildlifeRules.h"

namespace WildlifeRules
{
	bool IsActive(ECreature InCreature, EFarmSeason InSeason, float InHour, bool bInRaining)
	{
		switch (InCreature)
		{
		case ECreature::Butterfly:
			return (InSeason == EFarmSeason::Spring || InSeason == EFarmSeason::Summer)
				&& InHour >= 8.f && InHour < 18.f && !bInRaining;
		case ECreature::Firefly:
			return InSeason == EFarmSeason::Summer
				&& InHour >= 20.f && InHour < 26.f && !bInRaining;
		case ECreature::Bird:
			return InSeason != EFarmSeason::Winter
				&& InHour >= 6.f && InHour < 19.f && !bInRaining;
		case ECreature::Frog:
			return InSeason != EFarmSeason::Winter
				&& InHour >= 19.f && InHour < 26.f;
		default:
			return false;
		}
	}
}
