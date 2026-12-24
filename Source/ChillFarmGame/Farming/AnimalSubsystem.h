#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "AnimalYard.h"

#include "AnimalSubsystem.generated.h"

class AFarmAnimal;


// The animals of a world: holds its FAnimalYard, runs its night and keeps one actor per animal and one for the dog.
//
// The state is the yard alone. The actors only show it and are made again from it when needed.
UCLASS()
class CHILLFARMGAME_API UAnimalSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	const FAnimalYard& GetYard() const { return Yard; }

	// Changes the yard with a function that returns whether it did anything, and tells the listeners if so.
	bool Change(TFunctionRef<bool(FAnimalYard&)> InChange);

	// Replaces the whole yard, from a save game.
	void Restore(const FAnimalYard& InYard);

	// The night that ends InDay. The day cycle calls it directly, after the land has dried and before OnNight,
	// so the morning's autosave sees the eggs.
	void RunNight(int32 InDay);
	const FYardNight& GetLastNight() const { return LastNight; }

	// The day it is now, 1 in a world without a day cycle.
	int32 GetDay() const;

	// Lets the animals walk around: called once the places of the henhouse and the barn on the map are known.
	void StartActors();

public:
	FSimpleMulticastDelegate OnChanged;

private:
	void UpdateActors();
	AFarmAnimal* SpawnAnimal(int32 InId) const;

private:
	UPROPERTY(Transient)
	FAnimalYard Yard;

	FYardNight LastNight;

	bool bActorsStarted = false;
	// The hens, cows and sheep by their id.
	TMap<int32, TWeakObjectPtr<AFarmAnimal>> Actors;
	TWeakObjectPtr<AFarmAnimal> Dog;
};
