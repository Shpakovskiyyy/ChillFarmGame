#pragma once

#include "CoreMinimal.h"
#include "StationRecipes.h"
#include "StationBank.generated.h"

// What one busy station is doing. Idle is the absence of an entry, not a state value.
struct FStationJob
{
	FName Recipe = NAME_None;
	int32 Batches = 0;
	int32 ReadyAt = 0; // absolute game minutes: day * minutes per day + minute of the day
};

// The bank of processing stations: StationRecipes::BankStationCount stations, each idle or busy
// with one recipe. Stock is a TMap the caller owns; "now" is absolute game minutes the caller
// supplies. Starting takes the inputs at once, the output is collected when the time is up.
class CHILLFARMGAME_API FStationBank
{
public:
	// Takes input x batches from InOutStock and makes the station busy until InNow + minutes x
	// batches. False, and nothing changes (the stock is untouched), if the station is busy, the id
	// is outside 0..StationRecipes::BankStationCount-1, the recipe is unknown, batches is not
	// 1..StationRecipes::MaxBatchesPerStart, or the stock is short. Keys that reach 0 are dropped
	// from the stock, like Crafting::Craft.
	bool Start(int32 InStation, const FName& InRecipe, int32 InBatches, int32 InNow, TMap<FName, int32>& InOutStock);

	// Whether the station's job is done at InNow. False when idle or the id is bad.
	bool IsReady(int32 InStation, int32 InNow) const;

	// Minutes left until ready: 0 when idle, ready, or the id is bad. Never below 0.
	int32 Remaining(int32 InStation, int32 InNow) const;

	// Adds the output (output per batch x batches) to InOutStock and frees the station. Returns the
	// output count added, or 0 when not ready yet, idle, or the id is bad (the station stays as it
	// is).
	int32 Collect(int32 InStation, int32 InNow, TMap<FName, int32>& InOutStock);

	// What a station is doing, or nullptr when idle or the id is bad.
	const FStationJob* FindJob(int32 InStation) const;

	// The busy stations, by id. Read-only view.
	const TMap<int32, FStationJob>& GetJobs() const { return Jobs; }

	// Replaces the jobs with the given ones (loading a save). Entries whose id is outside the bank
	// are skipped; nothing else is validated here, like FarmlandRevert::SetTracked.
	void SetJobs(const TMap<int32, FStationJob>& InJobs);

private:
	TMap<int32, FStationJob> Jobs;
};

// One saved job: the bank's state for a station. Plain C++ state with GENERATED_BODY, the same way
// the save structs in Persistent/FarmSaveGame.h are written.
USTRUCT()
struct FSavedStationJob
{
	GENERATED_BODY()

	UPROPERTY()
	int32 Station = 0;

	UPROPERTY()
	FName Recipe = NAME_None;

	UPROPERTY()
	int32 Batches = 0;

	UPROPERTY()
	int32 ReadyAt = 0;
};

// The save for the bank: one entry per busy station, so the file holds only what the bank has; a
// missing id means idle. A save made before the bank existed has an empty array: every station is
// idle, which is what an older save must load as.
USTRUCT()
struct FStationBankSave
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FSavedStationJob> Jobs;

	// Captures the bank's jobs, sorted by station id for a stable file.
	void Save(const FStationBank& InBank);

	// Replaces the bank's jobs. Entries with an id outside the bank are skipped; an empty array
	// means all stations idle.
	void Load(FStationBank& InOutBank);
};
