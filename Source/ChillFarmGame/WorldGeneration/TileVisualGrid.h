#pragma once

#include "CoreMinimal.h"
#include "TileVisualKey.h"
#include "TileChunkVisualData.h"
#include "TileTerrain.h"

#include "GameFramework/Actor.h"
#include "Containers/Ticker.h"
#include "TileVisualGrid.generated.h"

class ANavMeshBoundsVolume;
class UHierarchicalInstancedStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;
class FTileGrid;
class UTileWorldSubsystem;
class UTilesVisualDataSet;
struct FStreamableHandle;


// Draws the tile map of the world's UTileWorldSubsystem.
//
// Holds no tile data of its own: everything it draws is read from the subsystem's grid, and it
// redraws the affected chunks when tiles change. The components it creates are transient, the map
// is regenerated from the seed rather than saved as thousands of instances.
//
// Only the chunks near a focus point have full detail (the player in a game, the camera in the editor):
// every chunk within StreamRadius when the map is built, then missing ones within BuildBudgetMs per
// frame as the focus moves, and chunks beyond StreamRadius * UnloadMargin are dropped. The chunk under
// the player and its neighbours are always built at once, so the player never stands where there is
// no ground. Regional maps fill the rest with distant terrain without collision or navigation.
UCLASS()
class CHILLFARMGAME_API ATileVisualGrid : public AActor
{
	GENERATED_BODY()

public:
	ATileVisualGrid();

	virtual void BeginDestroy() override;

public:
	// Drops every chunk, starts following the subsystem's grid and its changes, and builds the chunks
	// around the focus (all of them when streaming is off).
	void RebuildAll(UTileWorldSubsystem& InTileWorld, int32 InChunkSize, bool bInRegions = false);

	// Rebuilds the given chunks only.
	void RebuildChunks(const TSet<FIntPoint>& InChunks);

	void ClearAllChunks();

	// Starts loading the tile meshes and materials in the background (the visual set points at them
	// with soft references). The world generator calls it before it generates, so the art loads while
	// the generation passes run and is in memory by the time the chunks are built. Building never waits
	// on it: anything not loaded yet is loaded on the spot then.
	void RequestAssets();

	// Where the editor camera is; the editor module calls this every frame. In a game the player is
	// the focus instead.
	void SetViewFocus(const FVector& InLocation) { ViewFocus = InLocation; bHasViewFocus = true; }

public:
	// Tells the navigation system that the geometry inside the box changed.
	void FinalizeNavigation(const FBox& InDirtyArea);

	// Stretches the level's navmesh bounds volume over the whole map in a game, so the navmesh can reach
	// every tile whatever size of map was generated. The level is left as it is in the editor.
	void FitNavigationBounds(const FTileGrid& InGrid);

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	// Where chunks are drawn around: the player's pawn, else the PlayerStart in a game world; the editor
	// camera (SetViewFocus) in the editor, else the camera that rendered the last frame, else the
	// middle of the map.
	FVector GetFocus() const;

	// Distance in the XY plane from a point to a chunk's area.
	double GetChunkDistance(const FTileGrid& InGrid, const FIntPoint& InChunk, const FVector& InPoint) const;

	// Builds missing chunks near the focus and drops far ones. bBuildAll builds every missing chunk
	// in range now instead of within the frame's budget.
	void UpdateStreaming(bool bBuildAll);

	void MarkFarPatches(const FIntPoint& InChunk);
	void UpdateFarTerrain(const FTileGrid& InGrid, bool bBuildAll);

	// Streaming runs on the core ticker, every frame in the editor and in a game alike: an actor in
	// an editor world does not tick, and the editor camera must drive the chunks too.
	bool TickStreaming(float DeltaSeconds);

	// Logs what the drawn chunks cost: components, instances and how long a build took.
	void LogDrawnChunks(const TCHAR* InWhat, double InBuildSeconds) const;

	// bInCollisionLater: the smooth terrain's collision may be cooked on a worker and arrive a few frames
	// later. Only for chunks away from the focus, never for one something may be standing on.
	void BuildChunk(const FTileGrid& InGrid, const FIntPoint& InChunk, bool bInCollisionLater = false);

	// The chunk's smooth ground as one procedural mesh (TileTerrain), instead of tile, slope and cliff pieces.
	void BuildChunkTerrain(const FTileGrid& InGrid, const FIntPoint& InChunk, const FIntPoint& InFirst, const FIntPoint& InEnd, bool bInCollisionLater);

	// The terrain's colours, read from the tile materials' colour parameter (UTerrainSettings::ColorParameter).
	FTileTerrainPalette MakeTerrainPalette() const;

	void BuildChunkCliffs(const FTileGrid& InGrid, const FIntPoint& InChunk, const FIntPoint& InFirst, const FIntPoint& InEnd);

	// Water is drawn like any surface, so on its own a character could stand on it. Every water tile
	// gets an invisible box from the water up WaterBlockerLevels levels that blocks only characters
	// (traces for clicks and the camera pass through) and keeps the navmesh off the water.
	void BuildChunkWaterBlockers(const FTileGrid& InGrid, const FIntPoint& InChunk, const FIntPoint& InFirst, const FIntPoint& InEnd);
	UHierarchicalInstancedStaticMeshComponent* CreateChunkComponent(const FString& InBaseName, UStaticMesh* InMesh, UMaterialInterface* InMaterial);
	void DestroyChunk(const FIntPoint& InChunk);
	FBox GetChunkBounds(const FTileGrid& InGrid, const FIntPoint& InChunk) const;

	void HandleTilesChanged(TConstArrayView<FIntPoint> InTiles);
	void HandleWorldCleared();
	void UnbindFromTileWorld();

public:
	UPROPERTY(EditAnywhere, Category = "Tiles")
	UTilesVisualDataSet* TilesVisualSet = nullptr;

	// Water further than this from a bank, in tiles, counts as this far (see FTileWaterBankField). The
	// water material's colour and foam stop changing past it. A chunk reads the grid this far past its
	// border. Water never changes at runtime; if it does, chunks within this distance of a changed
	// tile must be rebuilt too.
	UPROPERTY(EditAnywhere, Category = "Tiles", meta = (ClampMin = "1", ClampMax = "16"))
	float WaterBankMaxDistance = 4.f;

	// Draw only the chunks near the focus. Off draws the whole map at once, which takes long on big maps.
	UPROPERTY(EditAnywhere, Category = "Streaming")
	bool bStreamChunks = true;

	// Chunks within this distance of the focus are drawn, in world units.
	UPROPERTY(EditAnywhere, Category = "Streaming", meta = (ClampMin = "1000"))
	float StreamRadius = 8000.f;

	// Chunks are dropped only beyond StreamRadius times this, so walking along the edge does not
	// rebuild the same chunks over and over.
	UPROPERTY(EditAnywhere, Category = "Streaming", meta = (ClampMin = "1"))
	float UnloadMargin = 1.3f;

	// Time per frame spent building chunks, in milliseconds. At least one missing chunk is built per frame.
	UPROPERTY(EditAnywhere, Category = "Streaming", meta = (ClampMin = "0.1"))
	float BuildBudgetMs = 4.f;

private:
	UPROPERTY(Transient)
	TMap<FIntPoint, FTileChunkVisualData> Chunks;

	UPROPERTY(Transient)
	TMap<FIntPoint, TObjectPtr<UProceduralMeshComponent>> FarPatches;

	TSet<FIntPoint> DirtyFarPatches;
	bool bRegions = false;

	// Terrain whose collision is still being cooked (bInCollisionLater). Once it is in, the navigation
	// is told to read the component again.
	TArray<TWeakObjectPtr<UProceduralMeshComponent>> TerrainAwaitingCollision;

	// Hands terrain whose late collision has arrived to the navigation again.
	void CheckLateCollision();

	UPROPERTY(Transient)
	TWeakObjectPtr<UTileWorldSubsystem> TileWorld;

	TWeakObjectPtr<ANavMeshBoundsVolume> NavMeshBoundsVolume;

	int32 ChunkSize = 64;

	FTSTicker::FDelegateHandle StreamingTicker;

	FVector ViewFocus = FVector::ZeroVector;
	bool bHasViewFocus = false;

	// Keeps the requested tile art loaded while the grid exists (RequestAssets).
	TSharedPtr<FStreamableHandle> AssetsHandle;
};
