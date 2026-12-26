#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "FarmHome.h"
#include "FarmInventory.h"
#include "TileData.h"

#include "FarmSaveSubsystem.generated.h"

class UCropSubsystem;
class UCropType;
class UDayCycleSubsystem;
class UFarmSaveGame;
class UFarmlandRevertSubsystem;
class UPathWearSubsystem;
class UWildSubsystem;
class UPlaceableSubsystem;
class UResourceSubsystem;
class UTileWorldSubsystem;
class UVillageSubsystem;
struct FSavedCrop;
struct FTileChange;

DECLARE_LOG_CATEGORY_EXTERN(LogFarmSave, Log, All);


// What a load did, when the map is not the one the save was made on.
struct FFarmLoadReport
{
	// The same seed and size, but generation now makes another map. Nothing below is counted otherwise.
	bool bMigrated = false;

	// Saved tiles by what became of them (see ETileCarry). The tiles of stations and placed things are not counted.
	int32 TilesKept = 0;
	int32 TilesRedone = 0;
	int32 TilesDropped = 0;

	// A seed for every crop whose field could not be carried over, and every placed thing without a place on
	// the new ground, with what was in it.
	FFarmInventory ReturnedSeeds;
	int32 CropsReturned = 0;
	int32 ThingsReturned = 0;
};


// Saves and loads the farm of a game world.
//
// A save is the generated map's fingerprint plus everything gameplay put on top of it: the tiles that
// differ from generation, the crops, the day and where the player stands. To know which tiles differ
// without keeping a second copy of the map, the subsystem remembers the generated value of every tile
// the first time something other than generation changes it. A tile that went back to its generated
// value (watered, then dried overnight) is not saved.
//
// Loading never regenerates: it puts the changed tiles back to their generated values, drops the crops,
// then applies the save. That works at the start of play (right after generation) and in the middle
// of it, and the visuals follow through the usual tile and crop events.
//
// When the generator changed since the save, the same seed gives another map. The farm is then moved
// onto it tile by tile (FarmSaveMigration). The crops that lost their field come back as seeds, the player
// starts at home when their place is gone, and the old save is kept in a slot of its own (Farm_Gen0_1a2b3c4d).
//
// A save never replaces another farm for good. When the slot holds one this farm was not loaded from or saved to
// (after New Game, or a load that was refused), that file is first kept in a slot of its own (Farm_Old_1a2b3c4d).
//
// Console: CFG.Save.Save [Slot], CFG.Save.Load [Slot], CFG.Save.Delete [Slot]. The game saves itself
// every morning (CFG.Save.Autosave) and loads the default slot when play starts (CFG.Save.LoadOnStart).
UCLASS()
class CHILLFARMGAME_API UFarmSaveSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static const FString DefaultSlot;

	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	// Follows these systems. Done by Initialize in a real world; tests call it on their own.
	// All but the first two are optional (only game worlds have them).
	void Bind(UTileWorldSubsystem& InTileWorld, UCropSubsystem& InCrops, UDayCycleSubsystem* InDays,
		UFarmlandRevertSubsystem* InRevert = nullptr, UResourceSubsystem* InResources = nullptr,
		UPlaceableSubsystem* InPlaceables = nullptr, UPathWearSubsystem* InPathWear = nullptr,
		UWildSubsystem* InWild = nullptr);

	// Nothing a save holds is put back under these villages' buildings. Optional, like the day cycle.
	void SetVillages(const UVillageSubsystem* InVillages);

public:
	// Hash of the tiles as generation left them. 0 when there is no map.
	uint32 GetGeneratedMapHash() const { return GeneratedMapHash; }

	// Tiles changed since the map was generated whose value is not their generated one any more.
	int32 NumChangedTiles() const;

	// Fills a save with the current state. The seed and the player are left to the caller.
	void Capture(UFarmSaveGame& OutSave) const;

	// Puts the world into the state of the save. Refused (false, with a reason) when the save is from
	// another seed or map size or a newer version; the world is then left untouched. A save of this seed
	// from a changed generator is carried over. The player, and the seeds in the report, are left to the caller.
	bool Apply(const UFarmSaveGame& InSave, FString* OutError = nullptr, FFarmLoadReport* OutReport = nullptr);

public:
	// Captures the world, the seed and the player's pawn and writes them to a slot. Another farm in that slot is kept
	// in a slot of its own first; when that fails, nothing is written.
	bool SaveToSlot(const FString& InSlot = DefaultSlot);

	// Reads a slot and applies it, moving the player's pawn to where it was saved, if that place is still there
	// (FindPlayerPlace).
	bool LoadFromSlot(const FString& InSlot = DefaultSlot);

	bool DeleteSlot(const FString& InSlot = DefaultSlot);

	// Called by the game mode once the map is generated, before the player spawns. Loads the default
	// slot when one exists and CFG.Save.LoadOnStart is on. True when the player should spawn where they were
	// saved (FindPlayerPlace).
	bool LoadOnStart(FTransform& OutPlayerTransform);

	// Where the save puts the player, after Apply. On a changed map (bInMigrated) that is the middle of the saved tile
	// on its new ground, and unset when it is under water now or something stands there.
	TOptional<FTransform> FindPlayerPlace(const UFarmSaveGame& InSave, bool bInMigrated) const;

	// Null when the slot is empty or holds something else. OutFile gets the slot's bytes as they are.
	UFarmSaveGame* ReadSlot(const FString& InSlot, TArray<uint8>* OutFile = nullptr) const;

	// Where another farm's file goes before a save replaces it in InSlot. The same file always gets the same slot.
	static FString GetReplacedSlot(const FString& InSlot, TConstArrayView<uint8> InFile);

	static uint32 HashTiles(TConstArrayView<FTileData> InTiles);

public:
	// The home the map of this seed and size has to be laid out around, to continue the farm in a slot: the one the
	// save holds, or InLevelHome with the saved fields for a save from before farm regions. Unset when the map picks the home itself: no
	// save, one that will not load, or a farm that already went to a farm region.
	FFarmHome FindKeptHome(int32 InSeed, FIntPoint InMapSize, const FFarmHome& InLevelHome, const FString& InSlot = DefaultSlot);
	static FFarmHome PickKeptHome(const UFarmSaveGame& InSave, int32 InSeed, FIntPoint InMapSize, const FFarmHome& InLevelHome);

	// The home the current map was laid out around, which every save of it carries. Set after the map.
	void SetKeptHome(const FFarmHome& InHome) { KeptHome = InHome; }

	// Refuses every save from now on. The menu's world holds only a piece of the farm, and must never write it
	// over the real one.
	void SetReadOnly() { bReadOnly = true; }

	// Puts the land the save carries into this world as a picture, with what stands and grows on it, and holds
	// the clock at the saved moment. Only in a read-only world. False, with the world untouched, when the save
	// carries none.
	bool ShowLand(const UFarmSaveGame& InSave);

private:
	void CaptureLand(const FVector& InPlayer, UFarmSaveGame& OutSave) const;
	void RestoreCrops(const UFarmSaveGame& InSave, TFunctionRef<void(const FSavedCrop&, const UCropType&)> InOnRefused);
	void HandleTileChanged(const FTileChange& InChange);
	void HandleWorldRebuilt();
	void HandleWorldCleared();
	void HandleDayStarted(int32 InDay);

	// Logs a load, and after a migration keeps the file it came from in a slot of its own: the next autosave
	// writes over the one it came from. InFile is that slot's bytes from before the load.
	void FinishLoad(const UFarmSaveGame& InSave, const FString& InSlot, const TArray<uint8>& InFile,
		const FFarmLoadReport& InReport);

	// Copies what the slot holds to GetReplacedSlot, unless it is this farm. False when it could not be kept.
	bool KeepReplacedFarm(const FString& InSlot) const;

	// The default slot, read once for the whole start: the generator asks first, then the load.
	UFarmSaveGame* ReadStartSave();
	void ForgetStartSave();

	// Gives the first player's farmer what the save carries, plus the seeds of crops that lost their field.
	void ApplyFarmer(const UFarmSaveGame& InSave, const FFarmInventory& InReturnedSeeds) const;
	int32 FindWorldSeed() const;

private:
	TWeakObjectPtr<UTileWorldSubsystem> TileWorld;
	TWeakObjectPtr<UCropSubsystem> Crops;
	TWeakObjectPtr<UDayCycleSubsystem> Days;
	TWeakObjectPtr<UFarmlandRevertSubsystem> Revert;
	TWeakObjectPtr<UResourceSubsystem> Resources;
	TWeakObjectPtr<UPlaceableSubsystem> Placeables;
	TWeakObjectPtr<UPathWearSubsystem> PathWear;
	TWeakObjectPtr<UWildSubsystem> Wild;
	TWeakObjectPtr<const UVillageSubsystem> Villages;

	// Generated value of every tile something other than generation has changed since the map was set.
	TMap<FIntPoint, FTileData> GeneratedTiles;

	UPROPERTY(Transient)
	TObjectPtr<UFarmSaveGame> StartSave;
	TArray<uint8> StartFile;

	// The slots that hold this farm: the one it was loaded from and those it was saved to.
	TSet<FString> OwnSlots;

	FFarmHome KeptHome;
	uint32 GeneratedMapHash = 0;
	bool bReadOnly = false;
};
