// A growth-points model of crops: growth per night, stages, stress and health, harvest yield.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "CropGrowthPoints.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FCropGrowthPointsSpec, "ChillFarmGame.Crops.GrowthPoints", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FCropGrowthPointsSpec)

void FCropGrowthPointsSpec::Define()
{
	Describe("Nightly growth", [this]()
	{
		It("multiplies water, fertility and sunlight", [this]()
		{
			const auto Check = [this](const TCHAR* InWhat, float InWater, int32 InFertility, float InSunlight, float InExpected)
			{
				TestEqual(InWhat, CropGrowthPoints::GetNightlyGrowth(10.f, InWater, InFertility, InSunlight), InExpected, 1.e-4f);
			};
			Check(TEXT("Everything best"), 1.f, 100, 1.f, 10.f);
			Check(TEXT("No fertility"), 1.f, 0, 1.f, 5.f);
			Check(TEXT("Half fertility"), 1.f, 50, 1.f, 7.5f);
			Check(TEXT("Half water"), 0.5f, 100, 1.f, 5.f);
			Check(TEXT("Half sun"), 1.f, 100, 0.5f, 5.f);
			Check(TEXT("No water"), 0.f, 100, 1.f, 0.f);
		});

		It("clamps its inputs", [this]()
		{
			TestEqual(TEXT("Too much of everything"), CropGrowthPoints::GetNightlyGrowth(10.f, 3.f, 500, 2.f), 10.f, 1.e-4f);
			TestEqual(TEXT("Negative base rate"), CropGrowthPoints::GetNightlyGrowth(-4.f, 1.f, 100, 1.f), 0.f, 1.e-4f);
		});
	});

	Describe("Stage", [this]()
	{
		It("counts the thresholds reached", [this]()
		{
			const TArray<float> Thresholds = { 10.f, 25.f, 50.f };
			TestEq(*this, TEXT("0"), CropGrowthPoints::GetStage(0.f, Thresholds), 0);
			TestEq(*this, TEXT("9.9"), CropGrowthPoints::GetStage(9.9f, Thresholds), 0);
			TestEq(*this, TEXT("10"), CropGrowthPoints::GetStage(10.f, Thresholds), 1);
			TestEq(*this, TEXT("24.9"), CropGrowthPoints::GetStage(24.9f, Thresholds), 1);
			TestEq(*this, TEXT("25"), CropGrowthPoints::GetStage(25.f, Thresholds), 2);
			TestEq(*this, TEXT("50"), CropGrowthPoints::GetStage(50.f, Thresholds), 3);
			TestEq(*this, TEXT("1000"), CropGrowthPoints::GetStage(1000.f, Thresholds), 3);
		});

		It("is 0 with no thresholds", [this]()
		{
			const TArray<float> None;
			TestEq(*this, TEXT("Stage"), CropGrowthPoints::GetStage(100.f, None), 0);
		});
	});

	Describe("Stress and health", [this]()
	{
		It("builds up on dry nights", [this]()
		{
			FCropHealth Crop;
			CropGrowthPoints::ApplyNight(Crop, 0.2f);
			TestEq(*this, TEXT("Night 1 health"), Crop.Health, 95);
			TestEq(*this, TEXT("Night 1 stress"), Crop.Stress, 1);
			CropGrowthPoints::ApplyNight(Crop, 0.2f);
			TestEq(*this, TEXT("Night 2 health"), Crop.Health, 85);
			TestEq(*this, TEXT("Night 2 stress"), Crop.Stress, 2);
			CropGrowthPoints::ApplyNight(Crop, 0.2f);
			TestEq(*this, TEXT("Night 3 health"), Crop.Health, 70);
			TestEq(*this, TEXT("Night 3 stress"), Crop.Stress, 3);
		});

		It("recovers when looked after", [this]()
		{
			FCropHealth Crop;
			Crop.Health = 70;
			Crop.Stress = 3;
			CropGrowthPoints::ApplyNight(Crop, 1.f);
			TestEq(*this, TEXT("Health"), Crop.Health, 80);
			TestEq(*this, TEXT("Stress"), Crop.Stress, 2);

			FCropHealth Nearly;
			Nearly.Health = 95;
			Nearly.Stress = 1;
			CropGrowthPoints::ApplyNight(Nearly, 1.f);
			TestEq(*this, TEXT("Health stops at 100"), Nearly.Health, 100);
			TestEq(*this, TEXT("Stress stops at 0"), Nearly.Stress, 0);
		});

		It("counts exactly the comfortable limit as comfortable", [this]()
		{
			FCropHealth Crop;
			Crop.Health = 50;
			Crop.Stress = 2;
			CropGrowthPoints::ApplyNight(Crop, 0.5f);
			TestEq(*this, TEXT("Health"), Crop.Health, 60);
			TestEq(*this, TEXT("Stress"), Crop.Stress, 1);
		});

		It("stops stress at the maximum", [this]()
		{
			FCropHealth Crop;
			Crop.Stress = 10;
			CropGrowthPoints::ApplyNight(Crop, 0.f);
			TestEq(*this, TEXT("Health"), Crop.Health, 50);
			TestEq(*this, TEXT("Stress"), Crop.Stress, 10);
		});

		It("withers at 0 health and does not come back", [this]()
		{
			FCropHealth Crop;
			Crop.Health = 1;
			TestFalse(TEXT("Alive at 1"), CropGrowthPoints::IsWithered(Crop));

			CropGrowthPoints::ApplyNight(Crop, 0.f);
			TestEq(*this, TEXT("Health"), Crop.Health, 0);
			TestTrue(TEXT("Withered"), CropGrowthPoints::IsWithered(Crop));

			const int32 StressBefore = Crop.Stress;
			CropGrowthPoints::ApplyNight(Crop, 1.f);
			TestEq(*this, TEXT("Still 0"), Crop.Health, 0);
			TestEq(*this, TEXT("Stress unchanged"), Crop.Stress, StressBefore);
		});
	});

	Describe("Harvest", [this]()
	{
		It("scales with health, with at least 1 while alive", [this]()
		{
			TestEq(*this, TEXT("100"), CropGrowthPoints::GetHarvestYield(4, 100), 4);
			TestEq(*this, TEXT("90"), CropGrowthPoints::GetHarvestYield(4, 90), 4);
			TestEq(*this, TEXT("60"), CropGrowthPoints::GetHarvestYield(4, 60), 2);
			TestEq(*this, TEXT("50"), CropGrowthPoints::GetHarvestYield(4, 50), 2);
			TestEq(*this, TEXT("10"), CropGrowthPoints::GetHarvestYield(4, 10), 1);
			TestEq(*this, TEXT("0"), CropGrowthPoints::GetHarvestYield(4, 0), 0);
			TestEq(*this, TEXT("Base 3, health 50"), CropGrowthPoints::GetHarvestYield(3, 50), 2);
			TestEq(*this, TEXT("No base yield"), CropGrowthPoints::GetHarvestYield(0, 100), 0);
		});
	});
}

#endif
