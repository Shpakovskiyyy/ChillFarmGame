// The henhouse, its night and the dog, without a world.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "AnimalYard.h"

using namespace TileTestUtils;

namespace AnimalYardSpecPrivate
{
	// A henhouse with one grown hen per happiness, ids from 1.
	FAnimalYard MakeYard(std::initializer_list<int32> InHappiness, int32 InFeed)
	{
		FAnimalYard Yard;
		Yard.Build();
		for (const int32 Happiness : InHappiness)
		{
			Yard.AddHen(1);
			Yard.Hens.Last().Happiness = Happiness;
		}
		Yard.AddFeed(InFeed);
		return Yard;
	}
}

BEGIN_DEFINE_SPEC(FAnimalYardSpec, "ChillFarmGame.Farming.AnimalYard", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FAnimalYardSpec)

void FAnimalYardSpec::Define()
{
	using AnimalYardSpecPrivate::MakeYard;

	Describe("The night", [this]()
	{
		It("feeds the least happy, then lays and hatches for the morning", [this]()
		{
			auto Yard = MakeYard({ 72, 40, 28 }, 2);
			Yard.Eggs = 1;
			Yard.AddIncubator();
			TestTrue(TEXT("Egg placed"), Yard.PlaceEgg(EIncubatorEgg::Chicken, 3));
			TestTrue(TEXT("Petted"), Yard.Pet(1, 5));

			const auto Night = Yard.RunNight(5);

			TestEq(*this, TEXT("Hungry but petted"), Yard.FindHen(1)->Happiness, 60);
			TestEq(*this, TEXT("Fed at 40"), Yard.FindHen(2)->Happiness, 45);
			TestEq(*this, TEXT("Fed at 28"), Yard.FindHen(3)->Happiness, 33);
			TestEq(*this, TEXT("Feed"), Yard.Feed, 0);
			TestEq(*this, TEXT("Eggs"), Yard.Eggs, 3);
			TestEq(*this, TEXT("Laid"), Night.Laid, 2);
			TestEq(*this, TEXT("Hungry"), Night.Hungry, 1);
			TestEq(*this, TEXT("Hatched"), Night.Hatched, 1);
			TestEq(*this, TEXT("Hens"), Yard.Hens.Num(), 4);
			TestEq(*this, TEXT("Born"), Yard.Hens.Last().DayBorn, 6);
			TestFalse(TEXT("Incubator empty"), Yard.bEggInIncubator);
		});

		It("lets a chick lay from its fifth day", [this]()
		{
			auto Yard = MakeYard({}, 10);
			Yard.AddIncubator();
			Yard.PlaceEgg(EIncubatorEgg::Chicken, 3);
			Yard.RunNight(4);
			TestEq(*this, TEXT("Not hatched after two nights"), Yard.Hens.Num(), 0);
			Yard.RunNight(5);
			TestEq(*this, TEXT("Hatched on day 6"), Yard.Hens.Num(), 1);

			for (int32 Day = 6; Day <= 9; ++Day) Yard.RunNight(Day);
			TestEq(*this, TEXT("No egg by day 10"), Yard.Eggs, 0);
			Yard.RunNight(10);
			TestEq(*this, TEXT("Happiness on day 11"), Yard.Hens[0].Happiness, 75);
			TestEq(*this, TEXT("First egg on day 11"), Yard.Eggs, 1);
		});

		It("keeps the incubator's egg while the henhouse is full", [this]()
		{
			auto Yard = MakeYard({ 50, 50, 50, 50 }, 0);
			Yard.AddIncubator();
			Yard.PlaceEgg(EIncubatorEgg::Chicken, 1);
			Yard.RunNight(10);
			TestTrue(TEXT("Still there"), Yard.bEggInIncubator);
			TestEq(*this, TEXT("Hens"), Yard.Hens.Num(), 4);

			Yard.Hens.Pop();
			Yard.RunNight(11);
			TestFalse(TEXT("Hatched once there was room"), Yard.bEggInIncubator);
			TestEq(*this, TEXT("Full again"), Yard.Hens.Num(), 4);
		});

		It("lays every second day between 30 and 69, and nothing hungry", [this]()
		{
			auto Odd = MakeYard({ 33, 45, 60 }, 3);
			Odd.RunNight(6);
			TestEq(*this, TEXT("Day 7"), Odd.Eggs, 0);
			Odd.AddFeed(3);
			Odd.RunNight(7);
			TestEq(*this, TEXT("Day 8"), Odd.Eggs, 3);

			auto Hungry = MakeYard({ 100 }, 0);
			Hungry.RunNight(7);
			TestEq(*this, TEXT("Hungry at 85"), Hungry.Eggs, 0);
		});

		It("feeds equally happy hens by id", [this]()
		{
			auto Yard = MakeYard({ 50, 50 }, 1);
			Yard.RunNight(1);
			TestEq(*this, TEXT("First"), Yard.FindHen(1)->Happiness, 55);
			TestEq(*this, TEXT("Second"), Yard.FindHen(2)->Happiness, 35);
		});
	});

	Describe("Looking after it", [this]()
	{
		It("does nothing before it is built", [this]()
		{
			FAnimalYard Yard;
			TestFalse(TEXT("Hen"), Yard.AddHen(1));
			TestFalse(TEXT("Feed"), Yard.AddFeed(10));
			TestFalse(TEXT("Incubator"), Yard.AddIncubator());
			TestFalse(TEXT("Egg"), Yard.PlaceEgg(EIncubatorEgg::Chicken, 1));
			TestTrue(TEXT("Build"), Yard.Build());
			TestFalse(TEXT("Build twice"), Yard.Build());
		});

		It("has room for four, and the bought ones are grown", [this]()
		{
			auto Yard = MakeYard({ 50, 50, 50 }, 0);
			TestTrue(TEXT("Fourth"), Yard.AddHen(9));
			TestFalse(TEXT("Fifth"), Yard.AddHen(9));
			TestTrue(TEXT("Grown"), FAnimalYard::IsGrown(Yard.Hens.Last(), 9));
		});

		It("pets a hen once a day", [this]()
		{
			auto Yard = MakeYard({ 50 }, 1);
			TestTrue(TEXT("First"), Yard.Pet(1, 4));
			TestFalse(TEXT("Again"), Yard.Pet(1, 4));
			TestFalse(TEXT("No such hen"), Yard.Pet(9, 4));
			Yard.RunNight(4);
			TestEq(*this, TEXT("Fed and petted"), Yard.Hens[0].Happiness, 58);
			TestTrue(TEXT("Next day"), Yard.Pet(1, 5));
		});

		It("gives the eggs once", [this]()
		{
			auto Yard = MakeYard({}, 0);
			Yard.Eggs = 3;
			TestEq(*this, TEXT("All"), Yard.TakeEggs(), 3);
			TestEq(*this, TEXT("None left"), Yard.TakeEggs(), 0);
		});
	});

	Describe("The dog", [this]()
	{
		It("loses affection by the days since it was petted, not more", [this]()
		{
			FAnimalYard Yard;
			Yard.DogLevel = 50;
			Yard.DogPettedDay = 10;
			TestEq(*this, TEXT("Two days"), Yard.GetDogAffection(12), 50);
			TestEq(*this, TEXT("Five days"), Yard.GetDogAffection(15), 41);
			TestEq(*this, TEXT("Asked again"), Yard.GetDogAffection(15), 41);
		});

		It("is petted once a day, from what is left", [this]()
		{
			FAnimalYard Yard;
			Yard.DogLevel = 50;
			Yard.DogPettedDay = 10;
			TestTrue(TEXT("Petted"), Yard.PetDog(15));
			TestFalse(TEXT("Again"), Yard.PetDog(15));
			TestEq(*this, TEXT("Affection"), Yard.GetDogAffection(15), 46);
		});
	});
}

#endif
