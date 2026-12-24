#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "DayCycleSubsystem.generated.h"

class UAnimalSubsystem;
class UCropSubsystem;
class UFarmlandRevertSubsystem;
class UPathWearSubsystem;
class UPlaceableSubsystem;
class UTileWorldSubsystem;


// A new day started. The argument is its number, the first day is 1.
DECLARE_MULTICAST_DELEGATE_OneParam(FOnDayStarted, int32);

// The night of the day given: after growth and evaporation, before the day number goes up.
// Overnight work that the morning's autosave must see goes here (the shipping payout, sleep).
DECLARE_MULTICAST_DELEGATE_OneParam(FOnNight, int32);


// Game time in days, and what happens overnight.
//
// A day lasts CFG.Farming.DayLengthSeconds of real time (0 stops the clock); "CFG.Farming.NextDay" skips
// to the next morning. The night is one ordered step, because its parts depend on each other: crops grow,
// except those the birds visit, a storm batters them, and empty dry farmland collects a neglected night, both before any water
// evaporates. A frost then kills the tender crops. Evaporation, faster in a heatwave, goes together with what
// the crops took from the soil or gave it. After that the placed things do their night's
// work, worn paths heal and the sprinklers water for the new day, less the rain it will bring; on a wet
// day they make up first for rain that had not started yet. Then the animals eat, lay and hatch, OnNight
// runs (payout, sleep), the day number goes up and OnDayStarted runs (the autosave).
UCLASS()
class CHILLFARMGAME_API UDayCycleSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	// Uses these systems for the night. Done by Initialize in a real world; tests call it on their own.
	void Bind(UTileWorldSubsystem& InTileWorld, UCropSubsystem& InCrops, UFarmlandRevertSubsystem* InRevert = nullptr,
		UPlaceableSubsystem* InPlaceables = nullptr, UPathWearSubsystem* InPathWear = nullptr, UAnimalSubsystem* InAnimals = nullptr);

public:
	int32 GetDay() const { return Day; }

	// How many crops the birds held back last night.
	int32 GetBirdVisits() const { return BirdVisits; }

	// How many crops last night's frost killed.
	int32 GetFrostKills() const { return FrostKills; }

	// How many crops last night's storm hit.
	int32 GetStormHits() const { return StormHits; }

	// How many giant crops formed last night.
	int32 GetNewGiants() const { return NewGiants; }

	// 0 at dawn, 1 at the end of the day.
	float GetTimeOfDay01() const;

	// Real seconds one day lasts (CFG.Farming.DayLengthSeconds). 0 when the clock is stopped.
	static float GetDayLengthSeconds();

	float GetSecondsIntoDay() const { return SecondsIntoDay; }

	// The point in today's clock loaded from a save, or 0 for a day that began at dawn.
	float GetRestoredTimeOfDay01() const { return RestoredTimeOfDay01; }

	// Sets the clock from a save game. No night runs and OnDayStarted is not broadcast.
	void RestoreTime(int32 InDay, float InSecondsIntoDay);

	// Clock hours until the day ends by itself. 0 when the clock is stopped.
	float GetHoursLeft() const;

	// Moves today's clock on at once. Nothing is lost: the weather and the sky read the clock, and the placed things
	// work through the minutes that passed at their next tick. The farmer's effects run on their own timers
	// (UFarmerComponent::TakeNap). False, and nothing happens, when the day would end first or the clock is stopped.
	bool PassHours(float InHours);

	// Runs the night and starts the next day.
	void StartNextDay();

	// Holds the clock where it is (the main menu shows one moment of the farm).
	void SetStopped(bool bInStopped) { bStopped = bInStopped; }

public:
	FOnNight OnNight;
	FOnDayStarted OnDayStarted;

private:
	int32 Day = 1;
	float SecondsIntoDay = 0.f;
	float RestoredTimeOfDay01 = 0.f;
	bool bStopped = false;

	TWeakObjectPtr<UTileWorldSubsystem> TileWorld;
	TWeakObjectPtr<UCropSubsystem> Crops;
	TWeakObjectPtr<UFarmlandRevertSubsystem> Revert;
	TWeakObjectPtr<UPlaceableSubsystem> Placeables;
	TWeakObjectPtr<UPathWearSubsystem> PathWear;
	TWeakObjectPtr<UAnimalSubsystem> Animals;

	int32 BirdVisits = 0;
	int32 FrostKills = 0;
	int32 StormHits = 0;
	int32 NewGiants = 0;
};
