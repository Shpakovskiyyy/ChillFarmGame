#include "AnimalBarn.h"

#include "AnimalCare.h"
#include "FeedStore.h"
#include "MilkYield.h"

int32 FAnimalBarn::Add(EAnimalKind InKind, int32 InHappiness)
{
	if (Animals.Num() >= MaxAnimals || LastId == MAX_int32) return 0;

	FBarnAnimal NewAnimal;
	NewAnimal.Id = ++LastId;
	NewAnimal.Kind = InKind;
	NewAnimal.Happiness = FMath::Clamp(InHappiness, 0, AnimalCare::MaxHappiness);
	Animals.Add(NewAnimal);
	return NewAnimal.Id;
}

bool FAnimalBarn::Pet(int32 InId)
{
	auto* Animal = FindAnimal(InId);
	if (!Animal) return false;

	Animal->bPetted = true;
	return true;
}

bool FAnimalBarn::Brush(int32 InId)
{
	auto* Animal = FindAnimal(InId);
	if (!Animal || Animal->Kind != EAnimalKind::Cow) return false;

	Animal->bBrushed = true;
	return true;
}

void FAnimalBarn::SetOutside(int32 InId, bool bInOutside)
{
	auto* Animal = FindAnimal(InId);
	if (!Animal) return;

	Animal->bOutside = bInOutside;
}

void FAnimalBarn::Night(int32& InOutFeedStore, bool bInRaining)
{
	// The feed goes to the first animals in id order: Feed takes as many as the store allows.
	const int32 Fed = FeedStore::Feed(InOutFeedStore, Animals.Num());

	for (int32 Index = 0; Index < Animals.Num(); ++Index)
	{
		auto& Animal = Animals[Index];
		const auto bFed = Index < Fed;

		FAnimalNight AnimalNight;
		AnimalNight.bFed = bFed;
		AnimalNight.bPetted = Animal.bPetted;
		AnimalNight.bInRain = bInRaining && Animal.bOutside;
		Animal.Happiness = AnimalCare::AfterNight(Animal.Happiness, AnimalNight);

		// The product is made from the happiness after the night's update; the rules give nothing
		// to an animal that was not fed.
		if (Animal.Kind == EAnimalKind::Chicken)
		{
			WaitingEggs += AnimalCare::GetEggs(Animal.Happiness, bFed);
		}
		else
		{
			WaitingMilk += MilkYield::Litres(Animal.Happiness / HappinessPerHeart, bFed, Animal.bBrushed);
		}

		// The day flags last one night.
		Animal.bPetted = false;
		Animal.bBrushed = false;
		Animal.bOutside = false;
	}
}

int32 FAnimalBarn::Collect(EProductKind InProduct)
{
	switch (InProduct)
	{
	case EProductKind::Egg:
	{
		const int32 Collected = WaitingEggs;
		WaitingEggs = 0;
		return Collected;
	}
	case EProductKind::Milk:
	{
		const int32 Collected = WaitingMilk;
		WaitingMilk = 0;
		return Collected;
	}
	default:
		return 0;
	}
}

int32 FAnimalBarn::GetHappiness(int32 InId) const
{
	const auto* Animal = FindAnimal(InId);
	return Animal ? Animal->Happiness : -1;
}

FAnimalBarnSave FAnimalBarn::Save() const
{
	FAnimalBarnSave Result;
	Result.Animals = Animals;
	Result.WaitingEggs = WaitingEggs;
	Result.WaitingMilk = WaitingMilk;
	Result.LastId = LastId;
	return Result;
}

void FAnimalBarn::Load(const FAnimalBarnSave& InSave)
{
	Animals = InSave.Animals;
	Animals.Sort([](const FBarnAnimal& A, const FBarnAnimal& B) { return A.Id < B.Id; });

	// Even a truncated or older save must not make an issued id available again.
	LastId = FMath::Max(LastId, InSave.LastId);
	if (!Animals.IsEmpty()) LastId = FMath::Max(LastId, Animals.Last().Id);
	if (Animals.Num() > MaxAnimals) Animals.SetNum(MaxAnimals);
	for (auto& Animal : Animals) Animal.Happiness = FMath::Clamp(Animal.Happiness, 0, AnimalCare::MaxHappiness);

	WaitingEggs = FMath::Max(InSave.WaitingEggs, 0);
	WaitingMilk = FMath::Max(InSave.WaitingMilk, 0);
}

FBarnAnimal* FAnimalBarn::FindAnimal(int32 InId)
{
	return Animals.FindByPredicate([InId](const FBarnAnimal& Animal) { return Animal.Id == InId; });
}

const FBarnAnimal* FAnimalBarn::FindAnimal(int32 InId) const
{
	return Animals.FindByPredicate([InId](const FBarnAnimal& Animal) { return Animal.Id == InId; });
}
