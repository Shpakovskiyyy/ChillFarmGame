// Which donation tier the total donated money reaches.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "CharityTier.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FCharityTierSpec, "ChillFarmGame.Farming.CharityTier", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FCharityTierSpec)

void FCharityTierSpec::Define()
{
	Describe("Tier", [this]()
	{
		It("gives the tier for each side of a threshold", [this]()
		{
			TestEq(*this, TEXT("0"), CharityTier::Tier(0), 0);
			TestEq(*this, TEXT("99"), CharityTier::Tier(99), 0);
			TestEq(*this, TEXT("100"), CharityTier::Tier(100), 1);
			TestEq(*this, TEXT("499"), CharityTier::Tier(499), 1);
			TestEq(*this, TEXT("500"), CharityTier::Tier(500), 2);
			TestEq(*this, TEXT("1999"), CharityTier::Tier(1999), 2);
			TestEq(*this, TEXT("2000"), CharityTier::Tier(2000), 3);
		});

		It("counts a negative total as 0", [this]()
		{
			TestEq(*this, TEXT("-5"), CharityTier::Tier(-5), 0);
			TestEq(*this, TEXT("Very negative"), CharityTier::Tier(-100000), 0);
		});

		It("never drops below tier 3 for a large total", [this]()
		{
			TestEq(*this, TEXT("A million"), CharityTier::Tier(1000000), 3);
		});
	});
}

#endif
