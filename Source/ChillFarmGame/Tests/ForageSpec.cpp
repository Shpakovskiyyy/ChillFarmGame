// How much forage spawns in a day.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Forage.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FForageSpec, "ChillFarmGame.Resources.Forage", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FForageSpec)

void FForageSpec::Define()
{
	Describe("Count", [this]()
	{
		It("gives each season its own count without rain", [this]()
		{
			TestEq(*this, TEXT("Spring"), Forage::Count(0, false), 6);
			TestEq(*this, TEXT("Summer"), Forage::Count(1, false), 4);
			TestEq(*this, TEXT("Autumn"), Forage::Count(2, false), 8);
			TestEq(*this, TEXT("Winter"), Forage::Count(3, false), 1);
		});

		It("adds 2 when it rained yesterday", [this]()
		{
			TestEq(*this, TEXT("Spring with rain"), Forage::Count(0, true), 8);
			TestEq(*this, TEXT("Winter with rain"), Forage::Count(3, true), 3);
			TestEq(*this, TEXT("Autumn with rain"), Forage::Count(2, true), 10);
		});

		It("gives 0 for any season number outside 0..3", [this]()
		{
			TestEq(*this, TEXT("Season 4"), Forage::Count(4, true), 0);
			TestEq(*this, TEXT("Season 4 without rain"), Forage::Count(4, false), 0);
			TestEq(*this, TEXT("Season -1"), Forage::Count(-1, false), 0);
			TestEq(*this, TEXT("Season -1 with rain"), Forage::Count(-1, true), 0);
		});
	});
}

#endif
