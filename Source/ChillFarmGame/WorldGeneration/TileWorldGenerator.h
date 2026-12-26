#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "FarmHome.h"
#include "GameFramework/Actor.h"
#include "RegionData.h"
#include "TileGridLayout.h"
#include "TileFarmSites.h"
#include "TileWorldGenerator.generated.h"

class ATileVisualGrid;
class FTileGrid;
class FTileGenerationRunner;
class SGenerationProgress;
class UGameViewportClient;
struct FTileGenerationContext;
class UBiomeTypeDataSet;
class UTileGenerationPass;
class UTilesGenerationRuleSet;
class UTileWorldSubsystem;

DECLARE_LOG_CATEGORY_EXTERN(LogTileWorldGenerator, Log, All);

DECLARE_MULTICAST_DELEGATE(FOnTerrainGenerated);


// Builds the tile map of the level from a seed.
//
// GenerateWorld runs the passes below in order on a fresh grid, hands the result to the world's
// UTileWorldSubsystem and asks the ATileVisualGrid to draw it. The same seed and settings always
// give the same map. In a game, wait for OnTerrainGenerated before using the map. Editor tools
// and commandlets get the finished map before GenerateWorld returns.
UCLASS()
class CHILLFARMGAME_API ATileWorldGenerator : public AActor
{
	GENERATED_BODY()

public:
	ATileWorldGenerator();

	virtual void PostLoad() override;
	virtual void Destroyed() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

public:
	UFUNCTION(CallInEditor, BlueprintCallable, Category = "Generation")
	void GenerateWorld();

	UFUNCTION(CallInEditor, BlueprintCallable, Category = "Generation")
	void CleanGeneratedWorld();

	// The game continues the farm in the default save slot, so the map may have to keep that farm's home. Call
	// before GenerateWorld; a new game does not.
	void ContinueSavedFarm() { bContinuesSavedFarm = true; }

	// The home this map was laid out around in place of its own, unset when the map picked it.
	const FFarmHome& GetKeptHome() const { return KeptHome; }

public:
	FOnTerrainGenerated& GetOnTerrainGenerated() { return OnTerrainGenerated; }

	// The layout the next generation will use.
	FTileGridLayout MakeLayout() const;

	// The pipeline, in order. Tools that run generation outside a level (the terrain report) copy it.
	const TArray<TObjectPtr<UTileGenerationPass>>& GetPasses() const { return Passes; }

	// Game thread only. Snapshot the optional regions for this run, including for the worker.
	TArray<const UTileGenerationPass*> MakePassList(bool bUseBuiltInRegions) const;

	// Regenerate when the level is opened in the editor (the map itself is not saved, only the seed).
	bool ShouldGenerateOnEditorLoad() const { return bGenerateWhenLevelOpens; }

	int32 GetWorldSeed() const { return WorldSeed; }

	const FFarmSiteSettings& GetFarmSiteSettings() const { return FarmSiteSettings; }

	// North-west tile of the plot the player picked for the farm, FIntPoint::NoneValue when none is
	// picked. Saved with the level; the map is regenerated from the seed, so the same plot comes back.
	FIntPoint GetChosenFarmSite() const { return RegionalFarm.Get(ChosenFarmSite); }

	// Picks the farm site with this north-west tile (FIntPoint::NoneValue clears it). Undoable in the editor.
	void SetChosenFarmSite(const FIntPoint& InSiteMin);

	// The chosen site on this grid, when one is picked and its plot is still flat land on one level
	// (a change of seed or settings can move the sites). False otherwise.
	bool FindChosenFarmSite(const FTileGrid& InGrid, FTileFarmSite& OutSite) const;

private:
	ATileVisualGrid* FindVisualGrid();
	bool TickGeneration(float DeltaTime);
	void UpdateProgress() const;
	void StopGeneration();

	// Hands the finished map to the world's subsystems. False when the world is going away.
	bool PublishTiles(FTileGenerationContext& Context);

	// The tile under the level's PlayerStart, for a farm without a chosen plot. NoneValue without one on the map.
	FIntPoint FindHomeTile() const;

	// Where the player is about to appear, when the map decides it: a chosen farm or a kept home.
	TOptional<FVector> FindStartFocus() const;

	// After the map is drawn: logs the times and tells everyone.
	void FinishPublishing(double InGenerationStart);

	// A level stores its own copy of the pass list, so a pass added to the default pipeline after the
	// level was saved would be missing there and silently never run. Puts every such pass back, right
	// after the default passes that come before it.
	void AddMissingDefaultPasses();

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Generation")
	int32 WorldSeed = 1;

	// Regenerate automatically when this level is opened in the editor.
	UPROPERTY(EditAnywhere, Category = "Generation")
	bool bGenerateWhenLevelOpens = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grid", meta = (ClampMin = "1", ClampMax = "2048"))
	int32 GridSizeX = 2048;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grid", meta = (ClampMin = "1", ClampMax = "2048"))
	int32 GridSizeY = 2048;

	// Edge length of one tile in world units.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grid", meta = (ClampMin = "1"))
	float GridTileSize = 100.f;

	// World height of one elevation level.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grid", meta = (ClampMin = "1"))
	float LevelHeight = 100.f;

	// World position of the outer corner of tile (0, 0).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grid")
	FVector GridOrigin = FVector::ZeroVector;

	// Tiles per side of one visual chunk. Smaller chunks redraw faster after a change, larger ones mean fewer components.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grid", meta = (ClampMin = "8", ClampMax = "256"))
	int32 ChunkSize = 32;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Data")
	UBiomeTypeDataSet* BiomeDataSet = nullptr;

	// Used for biomes that have no rule set of their own.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Data")
	UTilesGenerationRuleSet* DefaultTileGenerationRuleSet = nullptr;

	// Assigning any profile enables regions. Unassigned ids use their built-in settings.
	UPROPERTY(EditAnywhere, Category = "Data|Regions")
	TMap<ERegionId, TObjectPtr<URegionData>> RegionOverrides;

	// What a farm site is: plot size, spacing and how sites are scored. Used by the Roads and Farm Sites
	// passes, the Tile Inspector's site view and the game mode.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Farm Sites", meta = (ShowOnlyInnerProperties))
	FFarmSiteSettings FarmSiteSettings;

	// See GetChosenFarmSite. Picked in the Tile Inspector's Farm Sites section.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Farm Sites")
	FIntPoint ChosenFarmSite = FIntPoint::NoneValue;

	// Run in order. Each pass builds on the results of the ones before it. Passes the default pipeline
	// gained after the level was saved are added when the level loads, so turn a pass off with its
	// Enabled flag rather than removing it.
	UPROPERTY(EditAnywhere, Instanced, Category = "Passes")
	TArray<TObjectPtr<UTileGenerationPass>> Passes;

private:
	UPROPERTY(Transient)
	TObjectPtr<ATileVisualGrid> VisualGrid = nullptr;

	FOnTerrainGenerated OnTerrainGenerated;
	// Only for the published map. Never overwrite the plot saved on the level.
	TOptional<FIntPoint> RegionalFarm;
	FFarmHome KeptHome;
	bool bContinuesSavedFarm = false;
	TSharedPtr<FTileGenerationRunner> Runner;
	FTSTicker::FDelegateHandle GenerationTicker;
	TSharedPtr<SGenerationProgress> Progress;
	TWeakObjectPtr<UGameViewportClient> ProgressViewport;
	double GenerationStart = 0.0;
	bool bPausedForGeneration = false;

	// What a game does behind the loading screen, one after the other and a little every frame.
	enum class ELoadStep : uint8
	{
		Generating,	// the passes run on a worker
		Drawing,	// the chunks around the start are built
		Settling,	// the player is there; wait until the ground where they stand is complete
	};
	ELoadStep LoadStep = ELoadStep::Generating;
	double SettleDeadline = 0.0;

	// The map being published and how long that has taken, for the log.
	struct FPublished
	{
		FIntPoint Size = FIntPoint::ZeroValue;
		int32 Seed = 0;
		double Start = 0.0;
		double SaveCheckMs = 0.0;
		double TilesMs = 0.0;
		double ResourcesMs = 0.0;
		int32 NumFrames = 0;
	};
	FPublished Published;
};
