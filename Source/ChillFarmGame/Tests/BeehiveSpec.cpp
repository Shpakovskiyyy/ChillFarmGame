// How much honey a beehive gains overnight.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Beehive.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FBeehiveSpec, "ChillFarmGame.Farming.Beehive", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FBeehiveSpec)

void FBeehiveSpec::Define()
{
	Describe("AfterNight", [this]()
	{
		It("gains 1 with few flowers, 2 with 4 or more, in a good season", [this]()
		{
			TestEq(*this, TEXT("(0,0,Spring,false)"), Beehive::AfterNight(0, 0, EFarmSeason::Spring, false), 1);
			TestEq(*this, TEXT("(0,3,Summer,false)"), Beehive::AfterNight(0, 3, EFarmSeason::Summer, false), 1);
			TestEq(*this, TEXT("(0,4,Summer,false)"), Beehive::AfterNight(0, 4, EFarmSeason::Summer, false), 2);
			TestEq(*this, TEXT("(9,4,Autumn,false)"), Beehive::AfterNight(9, 4, EFarmSeason::Autumn, false), Beehive::Capacity);
		});

		It("gains nothing in winter or after a wet day", [this]()
		{
			TestEq(*this, TEXT("(5,10,Winter,false)"), Beehive::AfterNight(5, 10, EFarmSeason::Winter, false), 5);
			TestEq(*this, TEXT("(5,10,Spring,true)"), Beehive::AfterNight(5, 10, EFarmSeason::Spring, true), 5);
		});

		It("never goes above the capacity", [this]()
		{
			TestEq(*this, TEXT("Full stays full"), Beehive::AfterNight(Beehive::Capacity, 4, EFarmSeason::Autumn, false), Beehive::Capacity);
			TestEq(*this, TEXT("Overfull stays capacity"), Beehive::AfterNight(Beehive::Capacity + 5, 4, EFarmSeason::Autumn, false), Beehive::Capacity);
		});
	});
}

#endif
