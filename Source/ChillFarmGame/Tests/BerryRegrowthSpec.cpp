// How many berries a bush regrows since it was picked.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "BerryRegrowth.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FBerryRegrowthSpec, "ChillFarmGame.Resources.BerryRegrowth", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FBerryRegrowthSpec)

void FBerryRegrowthSpec::Define()
{
	Describe("Berries", [this]()
	{
		It("gives the first berries two days after the pick", [this]()
		{
			TestEq(*this, TEXT("0 days"), BerryRegrowth::Berries(0), 0);
			TestEq(*this, TEXT("1 day"), BerryRegrowth::Berries(1), 0);
			TestEq(*this, TEXT("2 days"), BerryRegrowth::Berries(2), 2);
			TestEq(*this, TEXT("3 days"), BerryRegrowth::Berries(3), 4);
		});

		It("stops at the maximum", [this]()
		{
			TestEq(*this, TEXT("4 days"), BerryRegrowth::Berries(4), 6);
			TestEq(*this, TEXT("10 days"), BerryRegrowth::Berries(10), 6);
		});

		It("counts negative input as 0", [this]()
		{
			TestEq(*this, TEXT("-3 days"), BerryRegrowth::Berries(-3), 0);
		});
	});

	Describe("IsBare", [this]()
	{
		It("is bare until the first berries are there", [this]()
		{
			TestTrue(TEXT("1 day"), BerryRegrowth::IsBare(1));
			TestFalse(TEXT("2 days"), BerryRegrowth::IsBare(2));
		});
	});
}

#endif
