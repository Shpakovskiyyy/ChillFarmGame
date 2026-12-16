// How many eggs a hen lays in a day.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "AnimalProduce.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FAnimalProduceSpec, "ChillFarmGame.Farming.AnimalProduce", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FAnimalProduceSpec)

void FAnimalProduceSpec::Define()
{
	Describe("EggsFor", [this]()
	{
		It("lays one egg every day at 70 or more happiness", [this]()
		{
			TestEq(*this, TEXT("(100,1)"), AnimalProduce::EggsFor(100, 1), 1);
			TestEq(*this, TEXT("(70,2)"), AnimalProduce::EggsFor(70, 2), 1);
			TestEq(*this, TEXT("(150,3) clamps happiness to 100"), AnimalProduce::EggsFor(150, 3), 1);
			for (int32 Day = 1; Day <= 28; ++Day)
				TestEq(*this, TEXT("Every day at 100"), AnimalProduce::EggsFor(100, Day), 1);
		});

		It("lays one egg on even days between 30 and 69 happiness", [this]()
		{
			TestEq(*this, TEXT("(69,2)"), AnimalProduce::EggsFor(69, 2), 1);
			TestEq(*this, TEXT("(69,3)"), AnimalProduce::EggsFor(69, 3), 0);
			TestEq(*this, TEXT("(30,4)"), AnimalProduce::EggsFor(30, 4), 1);
			TestEq(*this, TEXT("(30,5)"), AnimalProduce::EggsFor(30, 5), 0);
			for (int32 Happiness = 30; Happiness <= 69; ++Happiness)
			{
				TestEq(*this, TEXT("Even day"), AnimalProduce::EggsFor(Happiness, 10), 1);
				TestEq(*this, TEXT("Odd day"), AnimalProduce::EggsFor(Happiness, 11), 0);
			}
		});

		It("lays no egg below 30 happiness", [this]()
		{
			TestEq(*this, TEXT("(29,4)"), AnimalProduce::EggsFor(29, 4), 0);
			TestEq(*this, TEXT("(-5,2) clamps happiness to 0"), AnimalProduce::EggsFor(-5, 2), 0);
			for (int32 Happiness = 0; Happiness <= 29; ++Happiness)
				for (int32 Day = 1; Day <= 6; ++Day)
					TestEq(*this, TEXT("Unhappy hen"), AnimalProduce::EggsFor(Happiness, Day), 0);
		});

		It("lays no egg on a day below 1", [this]()
		{
			TestEq(*this, TEXT("(100,0)"), AnimalProduce::EggsFor(100, 0), 0);
			TestEq(*this, TEXT("(100,-3)"), AnimalProduce::EggsFor(100, -3), 0);
		});
	});
}

#endif
