#include "AnimalYard.h"

#include "AnimalCare.h"
#include "AnimalProduce.h"
#include "FeedStore.h"
#include "MilkYield.h"
#include "PetAffection.h"
#include "WoolRegrowth.h"


namespace AnimalYardPrivate
{
	FString GetHenName(int32 InId)
	{
		static const TCHAR* const Names[] = {
			TEXT("Clover"), TEXT("Pepper"), TEXT("Biscuit"), TEXT("Hazel"), TEXT("Juniper"), TEXT("Maple"),
			TEXT("Nutmeg"), TEXT("Poppy"), TEXT("Saffron"), TEXT("Willow"), TEXT("Olive"), TEXT("Barley") };
		return Names[FMath::Max(0, InId - 1) % UE_ARRAY_COUNT(Names)];
	}

	FString GetHerdName(int32 InId)
	{
		static const TCHAR* const Names[] = {
			TEXT("Daisy"), TEXT("Buttercup"), TEXT("Bramble"), TEXT("Heather"), TEXT("Rosie"), TEXT("Thistle"),
			TEXT("Bluebell"), TEXT("Moss"), TEXT("Marigold"), TEXT("Fern") };
		return Names[FMath::Max(0, InId - 1) % UE_ARRAY_COUNT(Names)];
	}

	// Whether the fleece has had a good time growing: fed on more nights than not.
	bool IsWellFed(const FYardHerdAnimal& InSheep, int32 InDays)
	{
		return InSheep.HungryNights * 2 < InDays;
	}
}


bool FAnimalYard::Build()
{
	if (bBuilt) return false;
	bBuilt = true;
	return true;
}

bool FAnimalYard::Upgrade()
{
	if (!bBuilt || Tier >= MaxTier) return false;
	Tier = FMath::Max(0, Tier) + 1;
	return true;
}

int32 FAnimalYard::GetPlaces(int32 InTier)
{
	// Each step costs much more than the one before, so it adds more too.
	static constexpr int32 Places[] = { 4, 8, 14, 24 };
	static_assert(UE_ARRAY_COUNT(Places) == MaxTier + 1);
	return Places[FMath::Clamp(InTier, 0, MaxTier)];
}

void FAnimalYard::AddBorn(int32 InDayBorn)
{
	auto& Hen = Hens.AddDefaulted_GetRef();
	Hen.Id = NextHenId++;
	Hen.Name = AnimalYardPrivate::GetHenName(Hen.Id);
	Hen.DayBorn = InDayBorn;
}

bool FAnimalYard::AddHen(int32 InDay)
{
	if (!HasRoom()) return false;
	AddBorn(InDay - DaysToGrow);
	return true;
}

bool FAnimalYard::AddFeed(int32 InCount)
{
	if ((!bBuilt && !bBarnBuilt) || InCount < 1) return false;
	Feed += InCount;
	return true;
}

bool FAnimalYard::Pet(int32 InId, int32 InDay)
{
	FYardAnimal* Animal = Hens.FindByPredicate([InId](const FYardHen& InHen) { return InHen.Id == InId; });
	if (!Animal) Animal = Herd.FindByPredicate([InId](const FYardHerdAnimal& InAnimal) { return InAnimal.Id == InId; });
	if (!Animal || Animal->LastPettedDay == InDay) return false;
	Animal->LastPettedDay = InDay;
	return true;
}

int32 FAnimalYard::TakeEggs()
{
	const int32 Taken = Eggs;
	Eggs = 0;
	return Taken;
}

bool FAnimalYard::AddIncubator()
{
	if (!bBuilt || bHasIncubator) return false;
	bHasIncubator = true;
	return true;
}

bool FAnimalYard::PlaceEgg(EIncubatorEgg InEgg, int32 InDay)
{
	if (!bHasIncubator || bEggInIncubator) return false;
	bEggInIncubator = true;
	IncubatorEgg = InEgg;
	IncubatorDay = InDay;
	return true;
}

const FYardHen* FAnimalYard::FindHen(int32 InId) const
{
	return Hens.FindByPredicate([InId](const FYardHen& InHen) { return InHen.Id == InId; });
}

const FYardHerdAnimal* FAnimalYard::FindInHerd(int32 InId) const
{
	return Herd.FindByPredicate([InId](const FYardHerdAnimal& InAnimal) { return InAnimal.Id == InId; });
}

const FYardAnimal* FAnimalYard::FindAnimal(int32 InId) const
{
	if (const FYardAnimal* Hen = FindHen(InId)) return Hen;
	return FindInHerd(InId);
}

bool FAnimalYard::BuildBarn()
{
	if (bBarnBuilt) return false;
	bBarnBuilt = true;
	return true;
}

bool FAnimalYard::AddToHerd(EHerdKind InKind, int32 InDay)
{
	if (!HasHerdRoom()) return false;
	auto& Animal = Herd.AddDefaulted_GetRef();
	Animal.Id = NextHenId++;
	Animal.Name = AnimalYardPrivate::GetHerdName(Animal.Id);
	Animal.Kind = InKind;
	Animal.LastShornDay = InDay;
	return true;
}

int32 FAnimalYard::CountHerd(EHerdKind InKind) const
{
	int32 Count = 0;
	for (const auto& Animal : Herd) if (Animal.Kind == InKind) ++Count;
	return Count;
}

int32 FAnimalYard::TakeMilk()
{
	const int32 Taken = Milk;
	Milk = 0;
	return Taken;
}

int32 FAnimalYard::GetWool() const
{
	int32 Total = 0;
	for (const auto& Animal : Herd) Total += Animal.Wool;
	return Total;
}

int32 FAnimalYard::Shear(int32 InDay)
{
	const int32 Total = GetWool();
	for (auto& Animal : Herd)
	{
		if (Animal.Wool < 1) continue;
		Animal.Wool = 0;
		Animal.HungryNights = 0;
		Animal.LastShornDay = InDay;
	}
	return Total;
}

int32 FAnimalYard::GetDogAffection(int32 InDay) const
{
	return PetAffection::Neglect(DogLevel, InDay - DogPettedDay);
}

bool FAnimalYard::PetDog(int32 InDay)
{
	if (DogPettedDay == InDay) return false;
	DogLevel = PetAffection::Pet(GetDogAffection(InDay));
	DogPettedDay = InDay;
	return true;
}

FYardNight FAnimalYard::RunNight(int32 InDay)
{
	FYardNight Night;
	if (!bBuilt && !bBarnBuilt) return Night;

	// The least happy eat first, so when feed runs short hunger goes round.
	TArray<FYardAnimal*> Order;
	for (auto& Hen : Hens) Order.Add(&Hen);
	for (auto& Animal : Herd) Order.Add(&Animal);
	Order.Sort([](const FYardAnimal& A, const FYardAnimal& B)
	{
		return A.Happiness != B.Happiness ? A.Happiness < B.Happiness : A.Id < B.Id;
	});

	const int32 Tomorrow = InDay + 1;
	Night.Fed = FeedStore::Feed(Feed, Order.Num());
	Night.Hungry = Order.Num() - Night.Fed;
	TSet<int32> FedIds;
	for (int32 Index = 0; Index < Order.Num(); ++Index)
	{
		auto& Animal = *Order[Index];
		FAnimalNight Care;
		Care.bFed = Index < Night.Fed;
		Care.bPetted = Animal.LastPettedDay == InDay;
		// The henhouse and the barn keep them dry.
		Care.bInRain = false;
		Animal.Happiness = AnimalCare::AfterNight(Animal.Happiness, Care);
		if (Care.bFed) FedIds.Add(Animal.Id);
	}

	for (const auto& Hen : Hens)
	{
		if (FedIds.Contains(Hen.Id) && IsGrown(Hen, Tomorrow)) Night.Laid += AnimalProduce::EggsFor(Hen.Happiness, Tomorrow);
	}
	Eggs += Night.Laid;

	for (auto& Animal : Herd)
	{
		const auto bFed = FedIds.Contains(Animal.Id);
		if (Animal.Kind == EHerdKind::Cow)
		{
			// A heart is ten points of happiness, and petting a cow is brushing it.
			constexpr int32 HappinessPerHeart = AnimalCare::MaxHappiness / MilkYield::MaxHearts;
			Night.Milk += MilkYield::Litres(Animal.Happiness / HappinessPerHeart, bFed, Animal.LastPettedDay == InDay);
			continue;
		}
		if (!bFed) ++Animal.HungryNights;
		const int32 Days = Tomorrow - Animal.LastShornDay;
		Animal.Wool = FMath::Max(Animal.Wool, WoolRegrowth::Wool(Days, AnimalYardPrivate::IsWellFed(Animal, Days)));
	}
	Milk += Night.Milk;

	// Without a free place the egg waits.
	if (bEggInIncubator && HasRoom() && Incubator::IsReady(IncubatorEgg, IncubatorDay, Tomorrow))
	{
		bEggInIncubator = false;
		AddBorn(Tomorrow);
		Night.Hatched = 1;
	}
	return Night;
}
