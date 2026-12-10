#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "TileData.h"

#include "FarmSaveSubsystem.generated.h"

class UCropSubsystem;
class UDayCycleSubsystem;
class UFarmSaveGame;
class UFarmlandRevertSubsystem;
class UTileWorldSubsystem;
struct FTileChange;

DECLARE_LOG_CATEGORY_EXTERN(LogFarmSave, Log, All);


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
	// The day cycle and the farmland revert tracker are optional (only game worlds have one).
	void Bind(UTileWorldSubsystem& InTileWorld, UCropSubsystem& InCrops, UDayCycleSubsystem* InDays,
		UFarmlandRevertSubsystem* InRevert = nullptr);

public:
	// Hash of the tiles as generation left them. 0 when there is no map.
	uint32 GetGeneratedMapHash() const { return GeneratedMapHash; }

	// Tiles changed since the map was generated whose value is not their generated one any more.
	int32 NumChangedTiles() const;

	// Fills a save with the current state. The seed and the player are left to the caller.
	void Capture(UFarmSaveGame& OutSave) const;

	// Puts the world into the state of the save. Refused (false, with a reason) when the save is from
	// another map or a newer version; the world is then left untouched. The player is left to the caller.
	bool Apply(const UFarmSaveGame& InSave, FString* OutError = nullptr);

public:
	// Captures the world, the seed and the player's pawn and writes them to a slot.
	bool SaveToSlot(const FString& InSlot = DefaultSlot);

	// Reads a slot and applies it, moving the player's pawn to where it was saved.
	bool LoadFromSlot(const FString& InSlot = DefaultSlot);

	bool DeleteSlot(const FString& InSlot = DefaultSlot);

	// Called by the game mode once the map is generated, before the player spawns. Loads the default
	// slot when one exists and CFG.Save.LoadOnStart is on. True when the save holds a player transform,
	// which is then where the player should spawn.
	bool LoadOnStart(FTransform& OutPlayerTransform);

	static uint32 HashTiles(TConstArrayView<FTileData> InTiles);

private:
	void HandleTileChanged(const FTileChange& InChange);
	void HandleWorldRebuilt();
	void HandleWorldCleared();
	void HandleDayStarted(int32 InDay);

	UFarmSaveGame* ReadSlot(const FString& InSlot) const;

	// Gives the first player's farmer what the save carries.
	void ApplyFarmer(const UFarmSaveGame& InSave) const;
	int32 FindWorldSeed() const;

private:
	TWeakObjectPtr<UTileWorldSubsystem> TileWorld;
	TWeakObjectPtr<UCropSubsystem> Crops;
	TWeakObjectPtr<UDayCycleSubsystem> Days;
	TWeakObjectPtr<UFarmlandRevertSubsystem> Revert;

	// Generated value of every tile something other than generation has changed since the map was set.
	TMap<FIntPoint, FTileData> GeneratedTiles;

	uint32 GeneratedMapHash = 0;
};
