// Paths worn by walking.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "PathWear.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FPathWearSpec, "ChillFarmGame.Farming.PathWear", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FPathWearSpec)

void FPathWearSpec::Define()
{
	Describe("AfterStep", [this]()
	{
		It("adds one, never above 100", [this]()
		{
			TestEq(*this, TEXT("0 -> 1"), PathWear::AfterStep(0), 1);
			TestEq(*this, TEXT("99 -> 100"), PathWear::AfterStep(99), 100);
			TestEq(*this, TEXT("100 stays 100"), PathWear::AfterStep(100), 100);
		});
	});

	Describe("AfterNight", [this]()
	{
		It("takes two back, never below 0", [this]()
		{
			TestEq(*this, TEXT("10 -> 8"), PathWear::AfterNight(10), 8);
			TestEq(*this, TEXT("2 -> 0"), PathWear::AfterNight(2), 0);
			TestEq(*this, TEXT("1 -> 0"), PathWear::AfterNight(1), 0);
			TestEq(*this, TEXT("0 stays 0"), PathWear::AfterNight(0), 0);
		});
	});

	Describe("IsTrodden", [this]()
	{
		It("is true at 20 and above", [this]()
		{
			TestFalse(TEXT("19 is not trodden"), PathWear::IsTrodden(19));
			TestTrue(TEXT("20 is trodden"), PathWear::IsTrodden(20));
			TestTrue(TEXT("100 is trodden"), PathWear::IsTrodden(100));
		});
	});
}

#endif
