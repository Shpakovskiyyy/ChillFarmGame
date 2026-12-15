// Farmer experience: level from total XP, XP left to the next level.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Experience.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FExperienceSpec, "ChillFarmGame.Farmer.Experience", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FExperienceSpec)

void FExperienceSpec::Define()
{
	Describe("LevelFor", [this]()
	{
		It("gives the level the total XP buys", [this]()
		{
			TestEq(*this, TEXT("0 XP"), Experience::LevelFor(0), 1);
			TestEq(*this, TEXT("99 XP"), Experience::LevelFor(99), 1);
			TestEq(*this, TEXT("100 XP"), Experience::LevelFor(100), 2);
			TestEq(*this, TEXT("299 XP"), Experience::LevelFor(299), 2);
			TestEq(*this, TEXT("300 XP"), Experience::LevelFor(300), 3);
			TestEq(*this, TEXT("4499 XP"), Experience::LevelFor(4499), 9);
			TestEq(*this, TEXT("4500 XP"), Experience::LevelFor(4500), 10);
		});

		It("counts negative XP as 0", [this]()
		{
			TestEq(*this, TEXT("-5 XP"), Experience::LevelFor(-5), 1);
			TestEq(*this, TEXT("-1000 XP"), Experience::LevelFor(-1000), 1);
		});

		It("never passes the highest level", [this]()
		{
			TestEq(*this, TEXT("far beyond level 10"), Experience::LevelFor(99999), Experience::MaxLevel);
			TestEq(*this, TEXT("far beyond, huge"), Experience::LevelFor(MAX_int32), Experience::MaxLevel);
		});
	});

	Describe("XpToNext", [this]()
	{
		It("gives the XP left until the next level", [this]()
		{
			TestEq(*this, TEXT("0 XP"), Experience::XpToNext(0), 100);
			TestEq(*this, TEXT("150 XP"), Experience::XpToNext(150), 150);
			TestEq(*this, TEXT("299 XP"), Experience::XpToNext(299), 1);
			TestEq(*this, TEXT("300 XP"), Experience::XpToNext(300), 300);
		});

		It("counts negative XP as 0", [this]()
		{
			TestEq(*this, TEXT("-5 XP"), Experience::XpToNext(-5), 100);
			TestEq(*this, TEXT("-1000 XP"), Experience::XpToNext(-1000), 100);
		});

		It("is 0 at the highest level", [this]()
		{
			TestEq(*this, TEXT("4500 XP"), Experience::XpToNext(4500), 0);
			TestEq(*this, TEXT("99999 XP"), Experience::XpToNext(99999), 0);
		});
	});
}

#endif
