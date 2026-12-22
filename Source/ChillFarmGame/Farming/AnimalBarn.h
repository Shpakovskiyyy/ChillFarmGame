#pragma once

#include "CoreMinimal.h"

#include "AnimalBarn.generated.h"

// What the barn keeps. At global scope: the header tool cannot reflect a type declared inside a
// namespace, and the save stores these enums by name.
UENUM()
enum class EAnimalKind : uint8
{
	Chicken,
	Cow,
};

// What the animals make and what waits in the barn until it is collected.
UENUM()
enum class EProductKind : uint8
{
	Egg,
	Milk,
};

// One animal as it stands during the day. Reflected so FAnimalBarnSave can hold it in a TArray.
USTRUCT()
struct FBarnAnimal
{
	GENERATED_BODY()

	// 1, 2, 3, ... given out by FAnimalBarn::Add, never reused, including after a Load.
	UPROPERTY()
	int32 Id = 0;

	UPROPERTY()
	EAnimalKind Kind = EAnimalKind::Chicken;

	// 0..100, changed only by the night: FAnimalBarn::Night.
	UPROPERTY()
	int32 Happiness = 50;

	// Day flags: Pet, Brush and SetOutside set them, every Night clears them again.
	UPROPERTY()
	bool bPetted = false;

	UPROPERTY()
	bool bBrushed = false;

	UPROPERTY()
	bool bOutside = false;
};

// What a save carries for one barn. A save holds only what differs from the generated world, and
// this struct stands on its own: putting it into UFarmSaveGame is a later task.
USTRUCT()
struct FAnimalBarnSave
{
	GENERATED_BODY()

	// In id order.
	UPROPERTY()
	TArray<FBarnAnimal> Animals;

	// What waits in the basket and in the tank until Collect.
	UPROPERTY()
	int32 WaitingEggs = 0;

	UPROPERTY()
	int32 WaitingMilk = 0;

	// An older herd can be saved again after this barn has issued higher ids.
	UPROPERTY()
	int32 LastId = 0;
};

// The barn: plain C++ state, no world, no actor. It holds up to MaxAnimals animals; one Night
// feeds them in id order, updates each happiness with AnimalCare::AfterNight, makes the day's
// product (AnimalCare::GetEggs, MilkYield::Litres) from the happiness after the update, and
// clears every day flag. The product waits here until Collect takes it.
class CHILLFARMGAME_API FAnimalBarn
{
public:
	// How many animals the barn holds; Add refuses beyond this.
	static inline constexpr int32 MaxAnimals = 8;

	// The happiness an animal starts with unless told otherwise.
	static inline constexpr int32 DefaultHappiness = 50;

	// Happiness is shown as hearts of ten.
	static inline constexpr int32 HappinessPerHeart = 10;

	// Clamps happiness to the care range. Returns the new id, or 0 when out of room or ids.
	int32 Add(EAnimalKind InKind, int32 InHappiness = DefaultHappiness);

	// Day actions. False when no animal inside has InId; Brush is also false for a chicken.
	bool Pet(int32 InId);
	bool Brush(int32 InId);
	void SetOutside(int32 InId, bool bInOutside);

	// One night: feed the first animals in id order with what the store holds, then every animal's
	// night (bInRain is the rain only for an animal outside), then the product from the happiness
	// after the update. Every day flag is cleared after the night.
	void Night(int32& InOutFeedStore, bool bInRaining);

	// Returns what waits for this product and sets it to 0.
	int32 Collect(EProductKind InProduct);

	// The animals, in id order; a read-only view.
	const TArray<FBarnAnimal>& GetAnimals() const { return Animals; }

	// The happiness of the animal with this id, or -1 when none is inside.
	int32 GetHappiness(int32 InId) const;

	// Takes a copy of the barn.
	FAnimalBarnSave Save() const;

	// Keeps the first MaxAnimals in id order and clamps happiness. The next id stays above
	// all ids in the save and all ids already issued by this barn.
	void Load(const FAnimalBarnSave& InSave);

private:
	FBarnAnimal* FindAnimal(int32 InId);
	const FBarnAnimal* FindAnimal(int32 InId) const;

private:
	TArray<FBarnAnimal> Animals;   // id order
	int32 WaitingEggs = 0;        // what waits in the basket
	int32 WaitingMilk = 0;        // what waits in the tank
	int32 LastId = 0;             // the highest id given out so far
};
