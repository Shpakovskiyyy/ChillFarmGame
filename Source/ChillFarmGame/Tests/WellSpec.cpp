// The village well: capacity, hourly refill, drawing.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Well.h"


using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FWellSpec, "ChillFarmGame.Resources.Well", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FWellSpec)

void FWellSpec::Define()
{
	Describe("starts full", [this]()
	{
		It("holds 20 water", [this]()
		{
			const FWell Well;
			TestEq(*this, TEXT("Initial water"), Well.Water, 20);
		});
	});

	Describe("Draw", [this]()
	{
		It("takes as much as it can", [this]()
		{
			FWell Well;
			TestEq(*this, TEXT("Draw 5"), Well.Draw(5), 5);
			TestEq(*this, TEXT("Left after drawing 5"), Well.Water, 15);
			TestEq(*this, TEXT("Draw 100"), Well.Draw(100), 15);
			TestEq(*this, TEXT("Left after drawing 100"), Well.Water, 0);
			TestEq(*this, TEXT("Draw 1 from empty"), Well.Draw(1), 0);
			TestEq(*this, TEXT("Left after drawing from empty"), Well.Water, 0);
		});

		It("does nothing for 0 or less", [this]()
		{
			FWell Well;
			TestEq(*this, TEXT("Draw 0"), Well.Draw(0), 0);
			TestEq(*this, TEXT("Draw -1"), Well.Draw(-1), 0);
			TestEq(*this, TEXT("Water unchanged"), Well.Water, 20);
		});
	});

	Describe("PassHours", [this]()
	{
		It("refills 1 per hour up to capacity", [this]()
		{
			FWell Well;
			Well.Draw(20);
			TestEq(*this, TEXT("Empty"), Well.Water, 0);
			Well.PassHours(3);
			TestEq(*this, TEXT("After 3 hours"), Well.Water, 3);
			Well.PassHours(50);
			TestEq(*this, TEXT("After 50 hours, capped"), Well.Water, 20);
		});

		It("does nothing for 0 or less", [this]()
		{
			FWell Well;
			Well.PassHours(-5);
			TestEq(*this, TEXT("Water unchanged"), Well.Water, 20);
		});
	});

	Describe("example sequence", [this]()
	{
		It("matches the numbers the design gives", [this]()
		{
			FWell Well;
			TestEq(*this, TEXT("Start"), Well.Water, 20);
			TestEq(*this, TEXT("Draw(5)"), Well.Draw(5), 5);
			TestEq(*this, TEXT("After Draw(5)"), Well.Water, 15);
			TestEq(*this, TEXT("Draw(100)"), Well.Draw(100), 15);
			TestEq(*this, TEXT("After Draw(100)"), Well.Water, 0);
			TestEq(*this, TEXT("Draw(1)"), Well.Draw(1), 0);
			Well.PassHours(3);
			TestEq(*this, TEXT("After PassHours(3)"), Well.Water, 3);
			Well.PassHours(50);
			TestEq(*this, TEXT("After PassHours(50)"), Well.Water, 20);
			TestEq(*this, TEXT("Draw(-1)"), Well.Draw(-1), 0);
			Well.PassHours(-5);
			TestEq(*this, TEXT("After PassHours(-5)"), Well.Water, 20);
		});
	});
}

#endif
