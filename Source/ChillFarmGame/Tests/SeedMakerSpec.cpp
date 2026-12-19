// Seeds from crops.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "SeedMaker.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FSeedMakerSpec, "ChillFarmGame.Farming.SeedMaker", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FSeedMakerSpec)

void FSeedMakerSpec::Define()
{
	Describe("Seeds", [this]()
	{
		It("is 1 plus quality, quality clamped to 0..3", [this]()
		{
			TestEq(*this, TEXT("Quality 0"), SeedMaker::Seeds(0), 1);
			TestEq(*this, TEXT("Quality 3"), SeedMaker::Seeds(3), 4);
			TestEq(*this, TEXT("Quality 7 clamps to 3"), SeedMaker::Seeds(7), 4);
			TestEq(*this, TEXT("Quality -1 clamps to 0"), SeedMaker::Seeds(-1), 1);
		});
	});

	Describe("Total", [this]()
	{
		It("is per-crop seeds times crops, negative crops count as 0", [this]()
		{
			TestEq(*this, TEXT("Quality 2, 5 crops"), SeedMaker::Total(2, 5), 15);
			TestEq(*this, TEXT("Quality 0, 0 crops"), SeedMaker::Total(0, 0), 0);
			TestEq(*this, TEXT("Negative crops"), SeedMaker::Total(3, -2), 0);
		});
	});
}

#endif
