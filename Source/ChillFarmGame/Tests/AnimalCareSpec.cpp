// How animal care changes happiness and how many eggs an animal lays.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "AnimalCare.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FAnimalCareSpec, "ChillFarmGame.Farming.AnimalCare", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FAnimalCareSpec)

void FAnimalCareSpec::Define()
{
	Describe("AfterNight", [this]()
	{
		It("adds fed, petted and rain, then clamps to 0..100", [this]()
		{
			FAnimalNight FedOnly;
			FedOnly.bFed = true;
			TestEq(*this, TEXT("Fed"), AnimalCare::AfterNight(50, FedOnly), 55);

			FAnimalNight Nothing;
			TestEq(*this, TEXT("Nothing"), AnimalCare::AfterNight(50, Nothing), 35);

			FAnimalNight All;
			All.bFed = true;
			All.bPetted = true;
			All.bInRain = true;
			TestEq(*this, TEXT("Fed, petted, rain"), AnimalCare::AfterNight(50, All), 53);

			FAnimalNight Happy;
			Happy.bFed = true;
			Happy.bPetted = true;
			TestEq(*this, TEXT("Clamped at 100"), AnimalCare::AfterNight(98, Happy), 100);

			FAnimalNight Rainy;
			Rainy.bInRain = true;
			TestEq(*this, TEXT("Clamped at 0"), AnimalCare::AfterNight(10, Rainy), 0);
		});
	});

	Describe("GetEggs", [this]()
	{
		It("needs feeding, and only a happy fed animal lays two", [this]()
		{
			TestEq(*this, TEXT("Fed at 80"), AnimalCare::GetEggs(80, true), 2);
			TestEq(*this, TEXT("Fed at 79"), AnimalCare::GetEggs(79, true), 1);
			TestEq(*this, TEXT("Not fed"), AnimalCare::GetEggs(90, false), 0);
		});
	});
}

#endif
