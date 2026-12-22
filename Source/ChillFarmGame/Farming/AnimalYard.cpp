#include "AnimalYard.h"

#include "AnimalCare.h"
#include "AnimalProduce.h"
#include "FeedStore.h"
#include "PetAffection.h"


namespace AnimalYardPrivate
{
	FString GetHenName(int32 InId)
	{
		static const TCHAR* const Names[] = {
			TEXT("Clover"), TEXT("Pepper"), TEXT("Biscuit"), TEXT("Hazel"), TEXT("Juniper"), TEXT("Maple"),
			TEXT("Nutmeg"), TEXT("Poppy"), TEXT("Saffron"), TEXT("Willow"), TEXT("Olive"), TEXT("Barley") };
		return Names[FMath::Max(0, InId - 1) % UE_ARRAY_COUNT(Names)];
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
	if (!bBuilt || InCount < 1) return false;
	Feed += InCount;
	return true;
}

bool FAnimalYard::Pet(int32 InId, int32 InDay)
{
	auto* Hen = Hens.FindByPredicate([InId](const FYardHen& InHen) { return InHen.Id == InId; });
	if (!Hen || Hen->LastPettedDay == InDay) return false;
	Hen->LastPettedDay = InDay;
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
	if (!bBuilt) return Night;

	// The least happy eat first, so when feed runs short hunger goes round.
	TArray<FYardHen*> Order;
	for (auto& Hen : Hens) Order.Add(&Hen);
	Order.Sort([](const FYardHen& A, const FYardHen& B)
	{
		return A.Happiness != B.Happiness ? A.Happiness < B.Happiness : A.Id < B.Id;
	});

	const int32 Tomorrow = InDay + 1;
	Night.Fed = FeedStore::Feed(Feed, Order.Num());
	Night.Hungry = Order.Num() - Night.Fed;
	for (int32 Index = 0; Index < Order.Num(); ++Index)
	{
		auto& Hen = *Order[Index];
		FAnimalNight Care;
		Care.bFed = Index < Night.Fed;
		Care.bPetted = Hen.LastPettedDay == InDay;
		// The henhouse keeps them dry.
		Care.bInRain = false;
		Hen.Happiness = AnimalCare::AfterNight(Hen.Happiness, Care);
		if (Care.bFed && IsGrown(Hen, Tomorrow)) Night.Laid += AnimalProduce::EggsFor(Hen.Happiness, Tomorrow);
	}
	Eggs += Night.Laid;

	// Without a free place the egg waits.
	if (bEggInIncubator && HasRoom() && Incubator::IsReady(IncubatorEgg, IncubatorDay, Tomorrow))
	{
		bEggInIncubator = false;
		AddBorn(Tomorrow);
		Night.Hatched = 1;
	}
	return Night;
}
