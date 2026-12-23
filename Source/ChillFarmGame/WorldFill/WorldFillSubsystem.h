#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ResourceLook.h"

#include "WorldFillSubsystem.generated.h"

class AWorldFillActor;
class UResourceSubsystem;
class UTileWorldSubsystem;
struct FTileData;


// Fills the generated map with resources and decoration (WorldFilling.md). Game, PIE and editor worlds.
//
// It spawns an AWorldFillActor (runtime PCG, settings in UWorldFillSettings) once the map exists and
// tells it which tiles changed, so only the cells holding them are generated again:
// - resources added or removed: their resource cells;
// - tiles whose decoration could change (surface, height, slope, soil, Occupied): their decoration
//   cells. Watering, which happens to many tiles at once, does not count.
//
// It also holds the placeholder materials of resource types without a mesh, so the PCG nodes can refer
// to them by path while the world lives.
UCLASS()
class CHILLFARMGAME_API UWorldFillSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

public:
	FResourceLook GetResourceLook(const UResourceTypeData& InType, uint8 InVariant);

	AWorldFillActor* GetFillActor() const { return FillActor; }

	// The height in the world nothing growing at a place may reach above, unset where anything may. A view that must
	// stay free (the menu's signpost) sets it before the ground cover is generated; it goes with the map.
	using FCoverCeiling = TFunction<TOptional<double>(const FVector2D& InPlace)>;
	void SetCoverCeiling(FCoverCeiling InCeiling) { CoverCeiling = MoveTemp(InCeiling); }
	const FCoverCeiling& GetCoverCeiling() const { return CoverCeiling; }

	// The generated cells and instances per mesh, and the average frame time (CFG.WorldFill.Report).
	FString MakeReport() const;
	void LogReport() const;

	// What decides a tile's decoration, packed: a change in it means the tile's decoration must be
	// worked out again. Watered and the other daily flags are left out.
	static uint32 DecorationKey(const FTileData& InTile);

private:
	void HandleWorldRebuilt();
	void HandleWorldCleared();
	void HandleTilesChanged(TConstArrayView<FIntPoint> InTiles);
	void HandleResourcesChanged(TConstArrayView<FIntPoint> InTiles);
	void HandleResourcesReset();

	// Spawns the fill actor (and a PCG world actor if the level has none), once there is a map.
	void EnsureDrawer();
	bool CanDraw() const;
	void RebuildDecorationKeys();

private:
	TWeakObjectPtr<UTileWorldSubsystem> TileWorld;
	TWeakObjectPtr<UResourceSubsystem> Resources;

	UPROPERTY(Transient)
	TObjectPtr<AWorldFillActor> FillActor = nullptr;

	FCoverCeiling CoverCeiling;

	// Per type id: the tinted material of its placeholder shape.
	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UMaterialInterface>> PlaceholderMaterials;

	// DecorationKey of every tile when the decoration was last worked out, by tile index.
	TArray<uint32> DecorationKeys;
};
