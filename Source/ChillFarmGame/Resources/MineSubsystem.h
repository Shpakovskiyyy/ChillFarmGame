#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "MineFloor.h"

#include "MineSubsystem.generated.h"

class AMineRoom;
class APawn;


// The mine: a room far below its entrance, in the same world, so no level is loaded. Because it lies right below, the
// tiles under it are the map's own as far as X and Y go: stations and reach work as they do above, and everything that
// touches the land has to ask IsInside first.
//
// The night brings whoever is still down there up, before the morning's autosave.
UCLASS()
class CHILLFARMGAME_API UMineSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	bool IsInside() const { return bInside; }

	// Where the player stands for the map and the save: the place they went down from while they are inside.
	FTransform GetSurfaceTransform(const APawn& InPawn) const;

	// Below InEntrance, the foot of the entrance. False when they are inside already.
	bool Enter(APawn& InPawn, const FVector& InEntrance);
	bool Leave();

	// Today's rocks, new ones on the first look of a day.
	const TArray<FMineSavedRock>& GetRocks();
	TArray<FIntPoint> GetRockTiles();

	// One hit. True on the one that breaks the rock.
	bool Strike(int32 InRock, int32 InPickaxeLevel);
	int32 GetHitsLeft(int32 InRock, int32 InPickaxeLevel);

	// The clay bed gives once a day. 0 when it has.
	bool HasClay();
	int32 DigClay(int32 InHoeLevel);

	const FSavedMine& GetSaved() const { return Mine; }
	// The player is on the surface after a load.
	void Restore(const FSavedMine& InMine);
	void SetEntrance(const FIntPoint& InTile) { Mine.Entrance = InTile; }

public:
	// A rock broke or the clay was dug.
	FSimpleMulticastDelegate OnChanged;

private:
	void EnsureToday();
	int32 GetToday() const;
	int32 GetSeed() const;
	void HandleNight(int32 InDay);
	void CloseRoom();
	// Forgets where a click sent them: that was on the other level.
	static void Halt(APawn& InPawn);

private:
	FSavedMine Mine;
	bool bInside = false;
	FTransform SurfaceTransform;
	TWeakObjectPtr<APawn> Visitor;

	UPROPERTY(Transient)
	TObjectPtr<AMineRoom> Room;
};
