#pragma once

#include "CoreMinimal.h"

#include "Incubator.h"

#include "AnimalYard.generated.h"


// The bigger animals, which live in the barn.
UENUM()
enum class EHerdKind : uint8
{
	// Gives milk every day it is fed.
	Cow,
	// Grows a fleece to shear.
	Sheep,
};


// What every animal of the farm has. Found by its id, never by a tile, so it survives a changed map. Hens and the
// herd take their ids from the same count, so an id names one animal.
USTRUCT()
struct CHILLFARMGAME_API FYardAnimal
{
	GENERATED_BODY()

	UPROPERTY()
	int32 Id = 0;

	UPROPERTY()
	FString Name;

	// 0..100 (AnimalCare).
	UPROPERTY()
	int32 Happiness = 50;

	// 0 when never petted: the first day is 1.
	UPROPERTY()
	int32 LastPettedDay = 0;
};


USTRUCT()
struct CHILLFARMGAME_API FYardHen : public FYardAnimal
{
	GENERATED_BODY()

	// The first morning it was there. A bought hen gets one far enough back to be grown.
	UPROPERTY()
	int32 DayBorn = 0;
};


// A cow or a sheep. They are bought grown.
USTRUCT()
struct CHILLFARMGAME_API FYardHerdAnimal : public FYardAnimal
{
	GENERATED_BODY()

	UPROPERTY()
	EHerdKind Kind = EHerdKind::Cow;

	// A sheep's fleece grows from here. The day it was bought until it is first shorn.
	UPROPERTY()
	int32 LastShornDay = 0;

	// Nights without feed since then.
	UPROPERTY()
	int32 HungryNights = 0;

	// Wool ready to shear. Once grown it stays, whatever the next nights bring.
	UPROPERTY()
	int32 Wool = 0;
};


// What one night did to the yard, for the morning summary.
struct FYardNight
{
	int32 Fed = 0;
	int32 Hungry = 0;
	int32 Laid = 0;
	int32 Hatched = 0;
	// Litres.
	int32 Milk = 0;
};


// Everything about the farm's animals: the henhouse with its hens, eggs and incubator, the barn with its cows and
// sheep, the feed they all share, and the dog.
//
// Plain data with its rules: it knows no world and no money. Each function does all of its work or none;
// paying for it is the caller's job. UAnimalSubsystem holds the one of a world and the save stores it as it is.
USTRUCT()
struct CHILLFARMGAME_API FAnimalYard
{
	GENERATED_BODY()

	// Upgrades of the henhouse (BuildingCost has the prices).
	static inline constexpr int32 MaxTier = 3;

	// Days from hatching until a chick is a hen and lays.
	static inline constexpr int32 DaysToGrow = 5;

	UPROPERTY()
	bool bBuilt = false;

	// 0 as it was built, and in saves from before it could grow.
	UPROPERTY()
	int32 Tier = 0;

	// North-west tile of the henhouse's lot, once it has been placed on this map.
	UPROPERTY()
	FIntPoint HouseTile = FIntPoint::NoneValue;

	UPROPERTY()
	int32 Feed = 0;

	// Laid and not collected yet. They never spoil.
	UPROPERTY()
	int32 Eggs = 0;

	UPROPERTY()
	TArray<FYardHen> Hens;

	UPROPERTY()
	int32 NextHenId = 1;

	UPROPERTY()
	bool bHasIncubator = false;

	UPROPERTY()
	bool bEggInIncubator = false;

	UPROPERTY()
	EIncubatorEgg IncubatorEgg = EIncubatorEgg::Chicken;

	UPROPERTY()
	int32 IncubatorDay = 0;

	// The dog's affection right after it was last petted. What it is today: GetDogAffection.
	UPROPERTY()
	int32 DogLevel = 0;

	UPROPERTY()
	int32 DogPettedDay = 0;

	// Cows and sheep the barn has room for.
	static inline constexpr int32 HerdPlaces = 6;

	// The barn needs no henhouse. Not built in saves from before there was one.
	UPROPERTY()
	bool bBarnBuilt = false;

	// North-west tile of the barn's lot, once it has been placed on this map.
	UPROPERTY()
	FIntPoint BarnTile = FIntPoint::NoneValue;

	UPROPERTY()
	TArray<FYardHerdAnimal> Herd;

	// Litres in the tank. It never spoils.
	UPROPERTY()
	int32 Milk = 0;

public:
	// Builds the henhouse. False when it stands already.
	bool Build();

	// The next size. False without a henhouse or for the biggest one.
	bool Upgrade();

	// Hens the henhouse has room for, chicks included.
	static int32 GetPlaces(int32 InTier);
	int32 GetPlaces() const { return GetPlaces(Tier); }

	bool HasRoom() const { return bBuilt && Hens.Num() < GetPlaces(); }

	// Adds a grown hen on this day. False without a henhouse or a free place.
	bool AddHen(int32 InDay);

	// False without a henhouse or barn to keep it in, or for a count below 1.
	bool AddFeed(int32 InCount);

	// Pets a hen, or brushes a cow or a sheep. False when there is no such animal or it was petted today.
	bool Pet(int32 InId, int32 InDay);

	// Takes every waiting egg and returns how many there were.
	int32 TakeEggs();

	// False without a henhouse, or when there is one already.
	bool AddIncubator();

	// Puts an egg in the incubator. False without one or when it is in use.
	bool PlaceEgg(EIncubatorEgg InEgg, int32 InDay);

	const FYardHen* FindHen(int32 InId) const;
	const FYardHerdAnimal* FindInHerd(int32 InId) const;
	// Of either kind.
	const FYardAnimal* FindAnimal(int32 InId) const;

	// Animals that eat one feed a night each.
	int32 GetEaters() const { return Hens.Num() + Herd.Num(); }

	// False when it stands already.
	bool BuildBarn();
	bool HasHerdRoom() const { return bBarnBuilt && Herd.Num() < HerdPlaces; }

	// Adds a grown cow or sheep on this day. False without a barn or a free place.
	bool AddToHerd(EHerdKind InKind, int32 InDay);
	int32 CountHerd(EHerdKind InKind) const;

	// Takes all the milk and returns how many litres there were.
	int32 TakeMilk();

	// Wool on all the sheep that are ready.
	int32 GetWool() const;
	// Shears them and returns their wool.
	int32 Shear(int32 InDay);

	static bool IsGrown(const FYardHen& InHen, int32 InDay) { return InDay >= InHen.DayBorn + DaysToGrow; }

	// The dog's affection on a day: what neglect has left of it since it was last petted. Worked out from the
	// last petting every time, because PetAffection::Neglect counts all the days at once.
	int32 GetDogAffection(int32 InDay) const;

	// False when the dog was petted today.
	bool PetDog(int32 InDay);

	// The night that ends InDay: feeds the least happy first, changes everyone's happiness, and has the eggs, chick,
	// milk and wool ready for the next morning. Does nothing without a henhouse or a barn.
	FYardNight RunNight(int32 InDay);

private:
	void AddBorn(int32 InDayBorn);
};
