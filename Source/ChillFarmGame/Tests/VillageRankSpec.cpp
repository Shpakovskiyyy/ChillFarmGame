// How much village reputation is worth as a rank.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "VillageRank.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FVillageRankSpec, "ChillFarmGame.Farming.VillageRank", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FVillageRankSpec)

void FVillageRankSpec::Define()
{
	Describe("Rank", [this]()
	{
		It("is the last threshold the reputation reaches", [this]()
		{
			TestEq(*this, TEXT("0"), VillageRank::Rank(0), 0);
			TestEq(*this, TEXT("Just below rank 1"), VillageRank::Rank(99), 0);
			TestEq(*this, TEXT("At rank 1"), VillageRank::Rank(100), 1);
			TestEq(*this, TEXT("Just below rank 2"), VillageRank::Rank(299), 1);
			TestEq(*this, TEXT("At rank 2"), VillageRank::Rank(300), 2);
			TestEq(*this, TEXT("At rank 3"), VillageRank::Rank(600), 3);
			TestEq(*this, TEXT("At rank 4"), VillageRank::Rank(1000), 4);
			TestEq(*this, TEXT("Past the top"), VillageRank::Rank(5000), 4);
		});

		It("counts negative reputation as 0", [this]()
		{
			TestEq(*this, TEXT("-5"), VillageRank::Rank(-5), 0);
		});
	});

	Describe("ToNext", [this]()
	{
		It("is what is missing for the next rank", [this]()
		{
			TestEq(*this, TEXT("0"), VillageRank::ToNext(0), 100);
			TestEq(*this, TEXT("250"), VillageRank::ToNext(250), 50);
			TestEq(*this, TEXT("999"), VillageRank::ToNext(999), 1);
		});

		It("is 0 at the top rank", [this]()
		{
			TestEq(*this, TEXT("1000"), VillageRank::ToNext(1000), 0);
			TestEq(*this, TEXT("Past the top"), VillageRank::ToNext(5000), 0);
		});

		It("counts negative reputation as 0", [this]()
		{
			TestEq(*this, TEXT("-5"), VillageRank::ToNext(-5), 100);
		});
	});
}

#endif
