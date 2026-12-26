#pragma once

#include "CoreMinimal.h"
#include "TileVisualKey.h"
#include "TileChunkVisualData.h"
#include "TileTerrain.h"

#include "GameFramework/Actor.h"
#include "Containers/Ticker.h"
#include "Tasks/Task.h"
#include "TileVisualGrid.generated.h"

class ANavMeshBoundsVolume;
class UHierarchicalInstancedStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;
class FTileGrid;
class UTileWorldSubsystem;
class UTilesVisualDataSet;
struct FStreamableHandle;
struct FTileChunkMesh;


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
//
// The meshes of the smooth terrain are computed on worker threads from a copy of the tiles around the
// chunk (TileChunkMesh); the frame's budget goes into their components. A chunk whose tiles change in a
// game keeps its old ground until the new one is ready.
UCLASS()
class CHILLFARMGAME_API ATileVisualGrid : public AActor
{
	GENERATED_BODY()

public:
	ATileVisualGrid();

	static FTileTerrainPalette ReadTerrainPalette(const UTilesVisualDataSet& InVisuals);

	// The drawn map's regions, null without them. Immutable, so it may be read on any thread.
	TSharedPtr<const RegionRules::FLayout> GetRegionLayout() const { return RegionLayout; }

	virtual void BeginDestroy() override;

public:
	// Drops every chunk, starts following the subsystem's grid and its changes, and builds the chunks
	// around the focus (all of them when streaming is off).
	void RebuildAll(UTileWorldSubsystem& InTileWorld, int32 InChunkSize, bool bInRegions = false);

	// RebuildAll in steps, for a loading screen: BeginRebuild starts it, then ContinueRebuild is called
	// every frame and works for about InBudgetMs. It returns true once everything in range is drawn;
	// OutFraction is how far it got. InFocus is where the player is about to appear, when known.
	void BeginRebuild(UTileWorldSubsystem& InTileWorld, int32 InChunkSize, bool bInRegions, const TOptional<FVector>& InFocus);
	bool ContinueRebuild(double InBudgetMs, float& OutFraction);

	// Streaming may take this long per frame instead of BuildBudgetMs while a loading screen hides the
	// world. Unset goes back to playing.
	void SetLoadingBudget(const TOptional<double>& InBudgetMs) { LoadingBudgetMs = InBudgetMs; }

	// Where the player is about to appear: the focus until there is a pawn.
	void SetStartFocus(const FVector& InLocation) { StartFocus = InLocation; }

	// One frame of streaming: shows finished chunks, starts missing ones and drops far ones. Runs by
	// itself every frame once a map is drawn.
	void UpdateStreaming();

	// True when every chunk in range of the focus is drawn as its tiles are now, and the ground under the
	// focus can be stood on.
	bool IsSettled() const;

	// True when every chunk right around a point is drawn and has its collision.
	bool IsSolidAround(const FVector& InPoint) const;

	// True while meshes are being computed on workers.
	bool IsComputing() const { return !MeshesInWork.IsEmpty(); }

	// The smooth ground of a chunk, null when it is not drawn.
	UProceduralMeshComponent* FindTerrain(const FIntPoint& InChunk) const;

	// Rebuilds the given chunks only. In a game this happens over the next few frames.
	void RebuildChunks(const TSet<FIntPoint>& InChunks);

	void ClearAllChunks();

	// The terrain's colours, read from the tile materials' colour parameter (UTerrainSettings::ColorParameter).
	FTileTerrainPalette MakeTerrainPalette() const;

	// Water a character may be on, because a bridge stands over it: it gets no invisible walls. Forgotten with the map.
	void SetOpenWater(TSet<FIntPoint> InTiles);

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

	// Chunks in range of a point that are not drawn, nearest first, with their distance.
	TArray<TPair<double, FIntPoint>> FindMissingChunks(const FTileGrid& InGrid, const FVector& InFocus) const;

	// Chunks this near to the focus are built at once: someone may stand on them.
	double GetMustBuildDistance(const FTileGrid& InGrid) const;

	// Drawn chunks near the focus whose collision is still cooking on a worker get it now.
	void CookCollisionAround(const FTileGrid& InGrid, const FVector& InFocus);

	// The smooth terrain's part of UpdateStreaming. Returns how many chunks were shown.
	int32 ShowFinishedChunks(const FTileGrid& InGrid, const FVector& InFocus, const TArray<TPair<double, FIntPoint>>& InMissing,
		double InStart, double InBudgetMs, FBox& OutDirtyArea);

	// Starts computing a chunk's mesh on a worker.
	void StartMesh(const FTileGrid& InGrid, const FIntPoint& InChunk, const FTileTerrainPalette& InPalette, UE::Tasks::ETaskPriority InPriority);

	// Takes a mesh from StartMesh, waiting for it if needed, and shows it. Returns false when only the
	// colours changed, so the navigation has nothing new to read.
	bool ShowMesh(const FTileGrid& InGrid, const FIntPoint& InChunk, bool bInCollisionLater);

	// True when changes to tiles are redrawn through StartMesh.
	bool RedrawsInBackground() const;

	void FinishRebuild(const FTileGrid& InGrid);

	void MarkFarPatches(const FIntPoint& InChunk);

	// Redraws the dirty patches, for about InBudgetMs. False when some are left.
	bool UpdateFarTerrain(const FTileGrid& InGrid, double InBudgetMs = UE_DOUBLE_BIG_NUMBER);

	// Streaming runs on the core ticker, every frame in the editor and in a game alike: an actor in
	// an editor world does not tick, and the editor camera must drive the chunks too.
	bool TickStreaming(float DeltaSeconds);

	// Logs what the drawn chunks cost: components, instances and how long a build took.
	void LogDrawnChunks(const TCHAR* InWhat, double InBuildSeconds) const;

	// The chunk's smooth ground as one procedural mesh, instead of tile, slope and cliff pieces, and its
	// water blockers. Returns false when the chunk was already drawn with this shape and only took the
	// new colours.
	// bInCollisionLater: the smooth terrain's collision may be cooked on a worker and arrive a few frames
	// later. Only for chunks away from the focus, never for one something may be standing on.
	bool ApplyMesh(const FTileGrid& InGrid, const FIntPoint& InChunk, FTileChunkMesh&& InMesh, bool bInCollisionLater);

	// Builds a chunk on this thread, whichever way the ground is drawn.
	void BuildChunk(const FTileGrid& InGrid, const FIntPoint& InChunk);

	void BuildChunkCliffs(const FTileGrid& InGrid, const FIntPoint& InChunk, const FIntPoint& InFirst, const FIntPoint& InEnd);

	// Water is drawn like any surface, so on its own a character could stand on it. Every water tile
	// gets an invisible box from the water up WaterBlockerLevels levels that blocks only characters
	// (traces for clicks and the camera pass through) and keeps the navmesh off the water.
	void BuildChunkWaterBlockers(const FTileGrid& InGrid, const FIntPoint& InChunk, const FIntPoint& InFirst, const FIntPoint& InEnd);
	UHierarchicalInstancedStaticMeshComponent* CreateChunkComponent(const FString& InBaseName, UStaticMesh* InMesh, UMaterialInterface* InMaterial);
	void DestroyChunk(const FIntPoint& InChunk);
	FBox GetChunkBounds(const FTileGrid& InGrid, const FIntPoint& InChunk) const;

	// The tiles of a chunk: [first, end).
	TPair<FIntPoint, FIntPoint> GetChunkTiles(const FTileGrid& InGrid, const FIntPoint& InChunk) const;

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

	// Time per frame spent on showing and dropping chunks, in milliseconds. One finished chunk is always
	// let through, so this is a target, not a limit.
	UPROPERTY(EditAnywhere, Category = "Streaming", meta = (ClampMin = "0.1"))
	float BuildBudgetMs = 4.f;

private:
	UPROPERTY(Transient)
	TMap<FIntPoint, FTileChunkVisualData> Chunks;

	UPROPERTY(Transient)
	TMap<FIntPoint, TObjectPtr<UProceduralMeshComponent>> FarPatches;

	TSet<FIntPoint> OpenWater;

	TSet<FIntPoint> DirtyFarPatches;
	bool bRegions = false;
	TSharedPtr<const RegionRules::FLayout> RegionLayout;

	// Meshes being computed, of chunks not drawn yet and of drawn ones whose tiles changed. Each task
	// owns its input, so forgetting one is all it takes to cancel it.
	struct FMeshInWork
	{
		UE::Tasks::TTask<TSharedPtr<FTileChunkMesh>> Task;

		// The tiles changed after the copy was made: compute it again once this one is shown.
		bool bOutdated = false;
	};
	TMap<FIntPoint, FMeshInWork> MeshesInWork;

	// From BeginRebuild to the last ContinueRebuild: the chunks to draw, nearest first, and how many are.
	struct FRebuild
	{
		TArray<FIntPoint> Chunks;
		int32 NumDone = 0;
		int32 NumStarted = 0;
		int32 NumFarPatches = 0;
		double Start = 0.0;
		double LongestStepMs = 0.0;
		FVector Focus = FVector::ZeroVector;
		FTileTerrainPalette Palette;
	};
	TOptional<FRebuild> Rebuild;

	// Where the player is about to appear; used until there is a pawn.
	TOptional<FVector> StartFocus;
	TOptional<double> LoadingBudgetMs;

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
