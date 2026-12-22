// The barn as the player experiences it: feeding, happiness and the day's product, with exactly the
// numbers the design asks for. No world needed: FAnimalBarn is plain state.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "AnimalBarn.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FAnimalBarnAcceptanceSpec, "ChillFarmGame.Farming.AnimalBarn", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FAnimalBarnAcceptanceSpec)

void FAnimalBarnAcceptanceSpec::Define()
{
	Describe("Night", [this]()
	{
		It("feeds a chicken at 50, petted and dry: happiness 58, 1 egg, the store empty", [this]()
		{
			FAnimalBarn Barn;
			const int32 Id = Barn.Add(EAnimalKind::Chicken);
			Barn.Pet(Id);
			int32 FeedStore = 1;
			Barn.Night(FeedStore, false);

			TestEq(*this, TEXT("Happiness"), Barn.GetHappiness(Id), 58);
			TestEq(*this, TEXT("Store"), FeedStore, 0);
			TestEq(*this, TEXT("Eggs waiting"), Barn.Collect(EProductKind::Egg), 1);
		});

		It("starves a chicken at 50 with an empty store: happiness 35, no egg", [this]()
		{
			FAnimalBarn Barn;
			const int32 Id = Barn.Add(EAnimalKind::Chicken);
			int32 FeedStore = 0;
			Barn.Night(FeedStore, false);

			TestEq(*this, TEXT("Happiness"), Barn.GetHappiness(Id), 35);
			TestEq(*this, TEXT("Eggs waiting"), Barn.Collect(EProductKind::Egg), 0);
			TestEq(*this, TEXT("Store stays"), FeedStore, 0);
		});

		It("leaves a chicken at 50 outside in the rain: fed +5 and rain -5 cancel, happiness 50", [this]()
		{
			FAnimalBarn Barn;
			const int32 Id = Barn.Add(EAnimalKind::Chicken);
			Barn.SetOutside(Id, true);
			int32 FeedStore = 1;
			Barn.Night(FeedStore, true);

			TestEq(*this, TEXT("Happiness"), Barn.GetHappiness(Id), 50);
			TestEq(*this, TEXT("Store"), FeedStore, 0);
			TestEq(*this, TEXT("Eggs waiting"), Barn.Collect(EProductKind::Egg), 1);
		});

		It("lays 2 eggs for a chicken at 78 that is fed and petted: happiness 86", [this]()
		{
			FAnimalBarn Barn;
			const int32 Id = Barn.Add(EAnimalKind::Chicken, 78);
			Barn.Pet(Id);
			int32 FeedStore = 1;
			Barn.Night(FeedStore, false);

			TestEq(*this, TEXT("Happiness"), Barn.GetHappiness(Id), 86);
			TestEq(*this, TEXT("Eggs waiting"), Barn.Collect(EProductKind::Egg), 2);
			TestEq(*this, TEXT("Nothing waits after Collect"), Barn.Collect(EProductKind::Egg), 0);
		});

		It("clamps a chicken at 98 to happiness 100", [this]()
		{
			FAnimalBarn Barn;
			const int32 Id = Barn.Add(EAnimalKind::Chicken, 98);
			Barn.Pet(Id);
			int32 FeedStore = 1;
			Barn.Night(FeedStore, false);

			TestEq(*this, TEXT("Happiness"), Barn.GetHappiness(Id), 100);
		});

		It("feeds the first animals in id order: 2 of 3 chickens are fed and lay 2 eggs", [this]()
		{
			FAnimalBarn Barn;
			const int32 First = Barn.Add(EAnimalKind::Chicken);
			const int32 Second = Barn.Add(EAnimalKind::Chicken);
			const int32 Third = Barn.Add(EAnimalKind::Chicken);
			TestEq(*this, TEXT("Ids"), First, 1);
			TestEq(*this, TEXT("Ids"), Second, 2);
			TestEq(*this, TEXT("Ids"), Third, 3);

			int32 FeedStore = 2;
			Barn.Night(FeedStore, false);

			TestEq(*this, TEXT("First fed"), Barn.GetHappiness(First), 55);
			TestEq(*this, TEXT("Second fed"), Barn.GetHappiness(Second), 55);
			TestEq(*this, TEXT("Third not fed"), Barn.GetHappiness(Third), 35);
			TestEq(*this, TEXT("Store"), FeedStore, 0);
			TestEq(*this, TEXT("Eggs waiting"), Barn.Collect(EProductKind::Egg), 2);
		});

		It("gives a cow at 50 that is fed and brushed 6 litres, not brushed 5, petted 58 and 5", [this]()
		{
			{
				FAnimalBarn Barn;
				const int32 Id = Barn.Add(EAnimalKind::Cow);
				Barn.Brush(Id);
				int32 FeedStore = 1;
				Barn.Night(FeedStore, false);

				TestEq(*this, TEXT("Happiness"), Barn.GetHappiness(Id), 55);
				TestEq(*this, TEXT("Milk"), Barn.Collect(EProductKind::Milk), 6);
			}
			{
				FAnimalBarn Barn;
				const int32 Id = Barn.Add(EAnimalKind::Cow);
				int32 FeedStore = 1;
				Barn.Night(FeedStore, false);

				TestEq(*this, TEXT("Happiness"), Barn.GetHappiness(Id), 55);
				TestEq(*this, TEXT("Milk"), Barn.Collect(EProductKind::Milk), 5);
			}
			{
				FAnimalBarn Barn;
				const int32 Id = Barn.Add(EAnimalKind::Cow);
				Barn.Pet(Id);
				int32 FeedStore = 1;
				Barn.Night(FeedStore, false);

				TestEq(*this, TEXT("Happiness"), Barn.GetHappiness(Id), 58);
				TestEq(*this, TEXT("Milk"), Barn.Collect(EProductKind::Milk), 5);
			}
		});

		It("resets the day flags every night: petted on night 1 only, +3 then", [this]()
		{
			FAnimalBarn Barn;
			const int32 Id = Barn.Add(EAnimalKind::Chicken);
			Barn.Pet(Id);
			int32 FeedStore = 2;
			Barn.Night(FeedStore, false);
			TestEq(*this, TEXT("Night 1: fed and petted"), Barn.GetHappiness(Id), 58);

			Barn.Night(FeedStore, false);
			TestEq(*this, TEXT("Night 2: fed, not petted"), Barn.GetHappiness(Id), 63);
		});
	});

	Describe("Collect", [this]()
	{
		It("returns the waiting eggs once, then nothing", [this]()
		{
			FAnimalBarn Barn;
			Barn.Add(EAnimalKind::Chicken);
			Barn.Add(EAnimalKind::Chicken);
			const int32 Third = Barn.Add(EAnimalKind::Chicken);
			int32 FeedStore = 2;
			Barn.Night(FeedStore, false);

			// Two fed hens at happiness 55 lay 1 egg each.
			TestEq(*this, TEXT("First collect"), Barn.Collect(EProductKind::Egg), 2);
			TestEq(*this, TEXT("Collect again"), Barn.Collect(EProductKind::Egg), 0);
			TestEq(*this, TEXT("No milk waits"), Barn.Collect(EProductKind::Milk), 0);
			TestEq(*this, TEXT("Ids kept"), Barn.GetHappiness(Third), 35);
		});
	});

	Describe("Add", [this]()
	{
		It("refuses the 9th animal and adds nothing", [this]()
		{
			FAnimalBarn Barn;
			for (int32 Id = 1; Id <= 8; ++Id) TestEq(*this, TEXT("Id"), Barn.Add(EAnimalKind::Chicken), Id);
			TestEq(*this, TEXT("9th"), Barn.Add(EAnimalKind::Chicken), 0);
			TestEq(*this, TEXT("Count"), Barn.GetAnimals().Num(), 8);
			TestEq(*this, TEXT("Last happiness"), Barn.GetHappiness(8), 50);
		});

		It("clamps a negative starting happiness to 0", [this]()
		{
			FAnimalBarn Barn;
			const int32 Id = Barn.Add(EAnimalKind::Chicken, -10);
			TestEq(*this, TEXT("Happiness"), Barn.GetHappiness(Id), 0);
			int32 FeedStore = 1;
			Barn.Night(FeedStore, false);
			TestEq(*this, TEXT("Gains 5 after a fed night"), Barn.GetHappiness(Id), 5);
		});
	});

	Describe("Save and load", [this]()
	{
		It("keeps animals, happiness and waiting products, and the next id after loading", [this]()
		{
			// The two hens lay one and two eggs. No feed remains for the cow.
			FAnimalBarn Barn;
			const int32 First = Barn.Add(EAnimalKind::Chicken);
			const int32 Second = Barn.Add(EAnimalKind::Chicken, 78);
			const int32 Third = Barn.Add(EAnimalKind::Cow);
			Barn.Pet(Second);
			int32 FeedStore = 2;
			Barn.Night(FeedStore, false);

			const auto Saved = Barn.Save();

			FAnimalBarn Loaded;
			Loaded.Load(Saved);
			const auto& Animals = Loaded.GetAnimals();
			if (!TestEq(*this, TEXT("Count"), Animals.Num(), 3)) return;
			TestEq(*this, TEXT("First kind"), Animals[0].Kind, EAnimalKind::Chicken);
			TestEq(*this, TEXT("Second kind"), Animals[1].Kind, EAnimalKind::Chicken);
			TestEq(*this, TEXT("Third kind"), Animals[2].Kind, EAnimalKind::Cow);
			TestEq(*this, TEXT("First"), Loaded.GetHappiness(First), 55);
			TestEq(*this, TEXT("Second"), Loaded.GetHappiness(Second), 86);
			TestEq(*this, TEXT("Third"), Loaded.GetHappiness(Third), 35);
			TestEq(*this, TEXT("Eggs wait"), Loaded.Collect(EProductKind::Egg), 3);
			TestEq(*this, TEXT("Unfed cow gives no milk"), Loaded.Collect(EProductKind::Milk), 0);
			TestEq(*this, TEXT("Next id"), Loaded.Add(EAnimalKind::Chicken), 4);
		});

		It("keeps a fed cow's milk until collection after loading", [this]()
		{
			FAnimalBarn Barn;
			Barn.Add(EAnimalKind::Cow);
			int32 FeedStore = 1;
			Barn.Night(FeedStore, false);
			FAnimalBarn Loaded;
			Loaded.Load(Barn.Save());
			TestEq(*this, TEXT("Milk waits"), Loaded.Collect(EProductKind::Milk), 5);
			TestEq(*this, TEXT("Empty tank"), Loaded.Collect(EProductKind::Milk), 0);
		});

		It("clamps happiness on entry and when loading", [this]()
		{
			FAnimalBarn Barn;
			const int32 Hen = Barn.Add(EAnimalKind::Chicken, 101);
			TestEq(*this, TEXT("On entry"), Barn.GetHappiness(Hen), 100);
			auto Saved = Barn.Save();
			if (!TestEq(*this, TEXT("Saved count"), Saved.Animals.Num(), 1)) return;
			Saved.Animals[0].Happiness = 150;
			Barn.Load(Saved);
			TestEq(*this, TEXT("On load"), Barn.GetHappiness(Hen), 100);
		});

		It("feeds the lowest id first even when saved in reverse order", [this]()
		{
			FAnimalBarn Barn;
			Barn.Add(EAnimalKind::Chicken);
			Barn.Add(EAnimalKind::Cow);
			auto Saved = Barn.Save();
			if (!TestEq(*this, TEXT("Saved count"), Saved.Animals.Num(), 2)) return;
			Saved.Animals.Swap(0, 1);
			Barn.Load(Saved);
			int32 FeedStore = 1;
			Barn.Night(FeedStore, false);
			TestEq(*this, TEXT("First fed"), Barn.GetHappiness(1), 55);
			TestEq(*this, TEXT("Second unfed"), Barn.GetHappiness(2), 35);
		});

		It("never reissues an id after loading an older save", [this]()
		{
			FAnimalBarn Barn;
			Barn.Add(EAnimalKind::Cow);
			const auto Saved = Barn.Save();
			TestEq(*this, TEXT("Issued"), Barn.Add(EAnimalKind::Chicken), 2);
			Barn.Load(Saved);
			FAnimalBarn Fresh;
			Fresh.Load(Barn.Save());
			TestEq(*this, TEXT("Next unused"), Barn.Add(EAnimalKind::Chicken), 3);
			TestEq(*this, TEXT("After saving again"), Fresh.Add(EAnimalKind::Chicken), 3);
		});

		It("truncates a save with more animals than the barn holds", [this]()
		{
			// A hand-made save, so the ten animals are not refused by Add before saving.
			FAnimalBarnSave Saved;
			for (int32 Animal = 1; Animal <= 10; ++Animal)
			{
				FBarnAnimal BarnAnimal;
				BarnAnimal.Id = Animal;
				BarnAnimal.Kind = EAnimalKind::Chicken;
				BarnAnimal.Happiness = 50;
				Saved.Animals.Add(BarnAnimal);
			}

			FAnimalBarn Loaded;
			Loaded.Load(Saved);  // Load truncates to the barn's size
			TestEq(*this, TEXT("Count"), Loaded.GetAnimals().Num(), 8);
			TestEq(*this, TEXT("8th kept"), Loaded.GetHappiness(8), 50);
			TestEq(*this, TEXT("The 9th is gone"), Loaded.Add(EAnimalKind::Chicken), 0);
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
