// What a ripe crop turns into when it is left on the field, and what it still gives.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "CropRipeness.h"

BEGIN_DEFINE_SPEC(FCropRipenessSpec, "ChillFarmGame.Crops.Ripeness", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FCropRipenessSpec)

void FCropRipenessSpec::Define()
{
	Describe("Stage by days since ripe", [this]()
	{
		It("follows the default windows", [this]()
		{
			const FCropRipenessWindows Windows;
			const auto Check = [this, &Windows](int32 InDay, ECropRipeness InExpected)
			{
				TestTrue(FString::Printf(TEXT("Day %d"), InDay), CropRipeness::GetStage(InDay, Windows) == InExpected);
			};
			Check(-1, ECropRipeness::Ripe);
			Check(0, ECropRipeness::Ripe);
			Check(2, ECropRipeness::Ripe);
			Check(3, ECropRipeness::Overripe);
			Check(6, ECropRipeness::Overripe);
			Check(7, ECropRipeness::Rotten);
			Check(9, ECropRipeness::Rotten);
			Check(10, ECropRipeness::Fallen);
			Check(1000, ECropRipeness::Fallen);
		});

		It("follows a crop's own windows", [this]()
		{
			FCropRipenessWindows Windows;
			Windows.RipeDays = 1;
			Windows.OverripeDays = 1;
			Windows.RottenDays = 1;
			TestTrue(TEXT("Day 0"), CropRipeness::GetStage(0, Windows) == ECropRipeness::Ripe);
			TestTrue(TEXT("Day 1"), CropRipeness::GetStage(1, Windows) == ECropRipeness::Overripe);
			TestTrue(TEXT("Day 2"), CropRipeness::GetStage(2, Windows) == ECropRipeness::Rotten);
			TestTrue(TEXT("Day 3"), CropRipeness::GetStage(3, Windows) == ECropRipeness::Fallen);
		});
	});

	Describe("Harvest", [this]()
	{
		It("gives all, then half rounded up, then nothing", [this]()
		{
			TestEqual(TEXT("Ripe"), CropRipeness::GetHarvestYield(ECropRipeness::Ripe, 3), 3);
			TestEqual(TEXT("Overripe"), CropRipeness::GetHarvestYield(ECropRipeness::Overripe, 3), 2);
			TestEqual(TEXT("Rotten"), CropRipeness::GetHarvestYield(ECropRipeness::Rotten, 3), 0);
			TestEqual(TEXT("Fallen"), CropRipeness::GetHarvestYield(ECropRipeness::Fallen, 3), 0);
			TestEqual(TEXT("Overripe of 1"), CropRipeness::GetHarvestYield(ECropRipeness::Overripe, 1), 1);
			TestEqual(TEXT("Overripe of 4"), CropRipeness::GetHarvestYield(ECropRipeness::Overripe, 4), 2);
		});
	});
}

#endif
