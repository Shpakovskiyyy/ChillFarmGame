#include "WildlifeRules.h"

namespace WildlifeRules
{
	// The first clock hour the butterfly is out.
	inline constexpr float ButterflyStartHour = 8.f;

	// The clock hour the butterfly goes in; the range starts here and ends here.
	inline constexpr float ButterflyEndHour = 18.f;

	// The first clock hour the firefly is out.
	inline constexpr float FireflyStartHour = 20.f;

	// The clock hour the firefly is out until: a firefly's night runs past midnight.
	inline constexpr float FireflyEndHour = 26.f;

	// The first clock hour the bird sings.
	inline constexpr float BirdStartHour = 6.f;

	// The clock hour the bird stops singing.
	inline constexpr float BirdEndHour = 19.f;

	// The first clock hour the frog calls.
	inline constexpr float FrogStartHour = 19.f;

	// The clock hour the frog calls until: a frog's evening runs past midnight.
	inline constexpr float FrogEndHour = 26.f;

	bool IsActive(ECreature InCreature, EFarmSeason InSeason, float InHour, bool bInRaining)
	{
		switch (InCreature)
		{
		case ECreature::Butterfly:
			return (InSeason == EFarmSeason::Spring || InSeason == EFarmSeason::Summer)
				&& InHour >= ButterflyStartHour && InHour < ButterflyEndHour && !bInRaining;
		case ECreature::Firefly:
			return InSeason == EFarmSeason::Summer
				&& InHour >= FireflyStartHour && InHour < FireflyEndHour && !bInRaining;
		case ECreature::Bird:
			return InSeason != EFarmSeason::Winter
				&& InHour >= BirdStartHour && InHour < BirdEndHour && !bInRaining;
		case ECreature::Frog:
			return InSeason != EFarmSeason::Winter
				&& InHour >= FrogStartHour && InHour < FrogEndHour;
		default:
			return false;
		}
	}
}
