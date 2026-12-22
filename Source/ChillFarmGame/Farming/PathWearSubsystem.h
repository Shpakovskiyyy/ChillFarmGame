#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "PathWearMap.h"

#include "PathWearSubsystem.generated.h"

class APathWearVisuals;
class UTileWorldSubsystem;
struct FSavedPathWear;
struct FTileChange;


// Paths worn into the grass by walking, next to the tiles: the tile itself stays grass, so it can still be tilled
// or built on, which clears the wear. The controller reports the steps, the night heals them.
UCLASS()
class CHILLFARMGAME_API UPathWearSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

	// Follows this tile world. Done by Initialize in a real world; tests call it on their own.
	void Bind(UTileWorldSubsystem& InTileWorld);

public:
	// The farmer walked onto the tile. Only free grass wears.
	void Step(const FIntPoint& InTile);
	void PassNight();

	const FPathWearMap& GetWear() const { return Wear; }
	const UTileWorldSubsystem* GetTileWorld() const { return TileWorld.Get(); }

	// Save game.
	void CaptureTo(TArray<FSavedPathWear>& OutSaved) const;
	// Replaces all wear. Tiles that can no longer wear are left out.
	void Restore(TConstArrayView<FSavedPathWear> InSaved);

public:
	// Other tiles are trodden now.
	FSimpleMulticastDelegate OnPathsChanged;

private:
	bool CanWear(const FIntPoint& InTile) const;
	void HandleTileChanged(const FTileChange& InChange);
	void HandleWorldReset();
	void UnbindFromTileWorld();

private:
	FPathWearMap Wear;
	TWeakObjectPtr<UTileWorldSubsystem> TileWorld;

	UPROPERTY(Transient)
	TObjectPtr<APathWearVisuals> Visuals = nullptr;
};
