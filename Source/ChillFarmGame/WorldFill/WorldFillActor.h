#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WorldFillActor.generated.h"

class UBoxComponent;
class UPCGComponent;
class UPCGGraph;
class UWorldFillSettings;
struct FTileGridLayout;


// Which of the world fill's two PCG components.
enum class EWorldFillLayer : uint8
{
	Resources,
	Decoration,
};


// Draws the world fill with runtime PCG (WorldFilling.md, design point 5): two partitioned
// components that generate cells around the player (and the editor camera) and drop them behind.
//
// - Resources: Resource Points into two static mesh spawners (blocking ones collide, the rest do not).
// - Decoration: Tile Points into Decoration Points into a spawner without collision.
//
// Both graphs are built here in C++ (hierarchical generation on 32 m cells, the same size as the tile
// chunks), so there is no graph asset to keep in step with the nodes. A box component as big as the
// map gives the components the area to partition.
//
// Holds no world data: the nodes read the tile world and resources when a cell generates. When those
// change, UWorldFillSubsystem names the tiles and the cells holding them are generated again.
UCLASS(NotPlaceable, Transient)
class CHILLFARMGAME_API AWorldFillActor : public AActor
{
	GENERATED_BODY()

public:
	AWorldFillActor();

	// Builds the graphs and the PCG components. Call once, right after spawning.
	void Setup(const UWorldFillSettings& InSettings);

	// Covers the map with the partition area and generates everything again.
	void FitToMap(const FTileGridLayout& InLayout);

	// Generates again the cells that hold these tiles.
	void RefreshTiles(EWorldFillLayer InLayer, TConstArrayView<FIntPoint> InTiles);

	// Generates every cell of both layers again.
	void RefreshAll();

	UPCGComponent* GetComponent(EWorldFillLayer InLayer) const;

	// The graphs Setup built, for tests and the inspector.
	static UPCGGraph* BuildResourcesGraph(UObject& InOuter, float InCullDistance, float InSwayDistance);
	static UPCGGraph* BuildDecorationGraph(UObject& InOuter, float InCullDistance, float InSwayDistance);

	// Grid cell size the graphs generate on, in world units.
	static constexpr double CellSize = 3200.0;

private:
	UPCGComponent* MakeComponent(FName InName, UPCGGraph* InGraph, float InRadius);

private:
	UPROPERTY(VisibleAnywhere, Category = "World Fill")
	TObjectPtr<UBoxComponent> Area;

	UPROPERTY(VisibleAnywhere, Category = "World Fill")
	TObjectPtr<UPCGComponent> ResourcesComponent;

	UPROPERTY(VisibleAnywhere, Category = "World Fill")
	TObjectPtr<UPCGComponent> DecorationComponent;

	// Where the tiles are, to turn a tile into the cell that draws it.
	FVector TileOrigin = FVector::ZeroVector;
	double TileSize = 100.0;
};
