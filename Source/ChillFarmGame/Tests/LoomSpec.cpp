// How much cloth the loom weaves.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Loom.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FLoomSpec, "ChillFarmGame.Farming.Loom", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FLoomSpec)

void FLoomSpec::Define()
{
	Describe("Ready", [this]()
	{
		It("weaves one at a time, four hours each", [this]()
		{
			TestEq(*this, TEXT("no hours"), Loom::Ready(3, 0), 0);
			TestEq(*this, TEXT("one piece of hours"), Loom::Ready(3, Loom::HoursPerCloth), 1);
			TestEq(*this, TEXT("three hours short of two full cloths"), Loom::Ready(3, 2 * Loom::HoursPerCloth + 3), 2);
			TestEq(*this, TEXT("far more hours than wool"), Loom::Ready(3, 100), 3);
		});

		It("needs wool", [this]()
		{
			TestEq(*this, TEXT("no wool"), Loom::Ready(0, 8), 0);
		});

		It("counts negatives as 0", [this]()
		{
			TestEq(*this, TEXT("negative wool"), Loom::Ready(-2, 8), 0);
			TestEq(*this, TEXT("negative hours"), Loom::Ready(3, -4), 0);
			TestEq(*this, TEXT("both negative"), Loom::Ready(-2, -4), 0);
		});
	});
}

#endif
