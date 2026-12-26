#include "TileVisualGrid.h"

#include "CFGCollision.h"
#include "FarTerrain.h"
#include "Generation/TileGenerationContext.h"
#include "Generation/TileGenerationPasses.h"
#include "TileWorldGenerator.h"
#include "TileGrid.h"
#include "TileChunkMesh.h"
#include "TileCliffs.h"
#include "TileNeighborResolver.h"
#include "TilePuddles.h"
#include "TileWaterBanks.h"
#include "TileWorldSubsystem.h"
#include "TilesVisualDataSet.h"
#include "TerrainSettings.h"
#include "TileTypeVisualData.h"

#include "NavigationSystem.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/Pawn.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "PhysicsEngine/BodySetup.h"
#include "ProceduralMeshComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogTileVisualGrid, Log, All);

namespace TileVisualGridPrivate
{
	constexpr double MillisecondsPerSecond = 1000.0;

	// Meshes computed at the same time while playing. Enough to keep ahead of a running farmer without
	// taking the workers the frame itself needs.
	constexpr int32 MaxMeshesInPlay = 3;

	double MsSince(double InStart) { return (FPlatformTime::Seconds() - InStart) * MillisecondsPerSecond; }

	// Only the regions flag crosses publication. Rebuild the small field once from the same
	// seed stream and profile overrides. Workers keep it alive even across a regeneration.
	TSharedPtr<const RegionRules::FLayout> MakeRegionLayout(const UWorld* World, const FTileGridLayout& Grid)
	{
		const auto* Generator = Cast<ATileWorldGenerator>(
			UGameplayStatics::GetActorOfClass(World, ATileWorldGenerator::StaticClass()));
		if (!Generator) return nullptr;

		const auto Passes = Generator->MakePassList(true);
		const auto* Pass = CastChecked<URegionLayoutPass>(Passes[0]);
		auto Layout = MakeShared<RegionRules::FLayout>();
		Layout->Profiles = Pass->Profiles;
		// MakeStream needs only the seed. Avoid allocating any generation fields.
		FTileGrid Empty;
		const auto Context = FTileGenerationContext(Empty, Generator->GetWorldSeed());
		const auto Stream = Context.MakeStream(RegionRules::LayoutSalt);
		Layout->Field = RegionRules::MakeField(Grid, Stream, Layout->Profiles);
		return Layout;
	}

	// A body exists before its ground is cooked, so look for the triangles themselves.
	bool HasCollision(UProceduralMeshComponent& InTerrain)
	{
		const auto* Setup = InTerrain.GetBodySetup();
		const auto* Body = InTerrain.GetBodyInstance();
		return Setup && !Setup->TriMeshGeometries.IsEmpty() && Body && Body->IsValidBodyInstance();
	}

	// While loading nothing else wants the workers.
	constexpr int32 MinMeshesInLoading = 2;
	int32 GetMaxMeshesInLoading() { return FMath::Max(MinMeshesInLoading, FTaskGraphInterface::Get().GetNumWorkerThreads()); }
}


ATileVisualGrid::ATileVisualGrid()
{
	PrimaryActorTick.bCanEverTick = false;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("RootComponent"));
	RootComponent->SetMobility(EComponentMobility::Static);
}

void ATileVisualGrid::RebuildAll(UTileWorldSubsystem& InTileWorld, int32 InChunkSize, bool bInRegions)
{
	BeginRebuild(InTileWorld, InChunkSize, bInRegions, {});
	float Fraction;
	auto bDone = false;
	while (!bDone) bDone = ContinueRebuild(UE_DOUBLE_BIG_NUMBER, Fraction);
}

void ATileVisualGrid::BeginRebuild(UTileWorldSubsystem& InTileWorld, int32 InChunkSize, bool bInRegions, const TOptional<FVector>& InFocus)
{
	ChunkSize = FMath::Max(1, InChunkSize);

	if (TileWorld.Get() != &InTileWorld)
	{
		UnbindFromTileWorld();
		TileWorld = &InTileWorld;
		InTileWorld.OnTilesChanged.AddUObject(this, &ATileVisualGrid::HandleTilesChanged);
		InTileWorld.OnWorldCleared.AddUObject(this, &ATileVisualGrid::HandleWorldCleared);
	}

	ClearAllChunks();
	bRegions = bInRegions;
	StartFocus = InFocus;

	const auto& Grid = InTileWorld.GetGrid();
	if (Grid.IsEmpty()) return;
	if (!TilesVisualSet)
	{
		UE_LOG(LogTileVisualGrid, Error, TEXT("'%s' Cannot draw tiles: TilesVisualSet is not assigned"), *GetNameSafe(this));
		return;
	}

	auto& Work = Rebuild.Emplace();
	if (bRegions) RegionLayout = TileVisualGridPrivate::MakeRegionLayout(GetWorld(), Grid.GetLayout());
	Work.Start = FPlatformTime::Seconds();
	FitNavigationBounds(Grid);
	Work.Focus = GetFocus();
	Work.Palette = MakeTerrainPalette();
	const auto Size = Grid.GetSize();
	if (!bStreamChunks)
	{
		for (int32 CY = 0; CY * ChunkSize < Size.Y; ++CY)
		{
			for (int32 CX = 0; CX * ChunkSize < Size.X; ++CX) Work.Chunks.Add(FIntPoint(CX, CY));
		}
		return;
	}

	for (const auto& [Distance, Chunk] : FindMissingChunks(Grid, Work.Focus)) Work.Chunks.Add(Chunk);
	if (!bRegions || !UTerrainSettings::UseSmoothTerrain()) return;

	const int32 Span = ChunkSize * FarTerrain::ChunksPerPatch;
	for (int32 Y = 0; Y * Span < Size.Y; ++Y)
	{
		for (int32 X = 0; X * Span < Size.X; ++X) DirtyFarPatches.Add(FIntPoint(X, Y));
	}
	Work.NumFarPatches = DirtyFarPatches.Num();
}

bool ATileVisualGrid::ContinueRebuild(double InBudgetMs, float& OutFraction)
{
	using namespace TileVisualGridPrivate;
	OutFraction = 1.f;
	const auto* World = TileWorld.Get();
	if (!Rebuild || !World || !World->HasTiles())
	{
		Rebuild.Reset();
		return true;
	}
	TRACE_CPUPROFILER_EVENT_SCOPE(ATileVisualGrid::ContinueRebuild);

	const auto Start = FPlatformTime::Seconds();
	const auto& Grid = World->GetGrid();
	auto& Work = *Rebuild;
	const auto bInSteps = InBudgetMs < UE_DOUBLE_BIG_NUMBER;
	const auto bSmooth = UTerrainSettings::UseSmoothTerrain();
	const int32 MaxMeshes = GetMaxMeshesInLoading();
	while (Work.NumDone < Work.Chunks.Num() && MsSince(Start) < InBudgetMs)
	{
		const auto Chunk = Work.Chunks[Work.NumDone];
		if (!bSmooth)
		{
			BuildChunk(Grid, Chunk);
			++Work.NumDone;
			continue;
		}

		for (; Work.NumStarted < Work.Chunks.Num() && Work.NumStarted < Work.NumDone + MaxMeshes; ++Work.NumStarted)
		{
			StartMesh(Grid, Work.Chunks[Work.NumStarted], Work.Palette, UE::Tasks::ETaskPriority::Normal);
		}
		// In steps, a mesh that is still being computed is picked up next frame.
		if (bInSteps && !MeshesInWork.FindChecked(Chunk).Task.IsCompleted()) break;

		// In steps the collision cooks on a worker: the loading screen stays up until the ground around the player has it (IsSettled).
		ShowMesh(Grid, Chunk, bInSteps);
		++Work.NumDone;
	}

	auto bDone = Work.NumDone == Work.Chunks.Num();
	if (bDone) bDone = UpdateFarTerrain(Grid, InBudgetMs - MsSince(Start));
	Work.LongestStepMs = FMath::Max(Work.LongestStepMs, MsSince(Start));

	// How much of a chunk's time one far patch takes, for the progress bar.
	constexpr auto PatchShare = 0.1f;
	const auto Total = Work.Chunks.Num() + Work.NumFarPatches * PatchShare;
	if (Total > 0.f) OutFraction = (Work.NumDone + (Work.NumFarPatches - DirtyFarPatches.Num()) * PatchShare) / Total;
	if (!bDone) return false;

	OutFraction = 1.f;
	FinishRebuild(Grid);
	return true;
}

void ATileVisualGrid::FinishRebuild(const FTileGrid& InGrid)
{
	const auto Work = MoveTemp(*Rebuild);
	Rebuild.Reset();
	const auto& Layout = InGrid.GetLayout();

	if (bStreamChunks)
	{
		if (!StreamingTicker.IsValid())
		{
			StreamingTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &ATileVisualGrid::TickStreaming));
		}
		FBox DirtyArea(ForceInit);
		for (const auto& Chunk : Work.Chunks) DirtyArea += GetChunkBounds(InGrid, Chunk);
		if (DirtyArea.IsValid) FinalizeNavigation(DirtyArea);
	}
	else
	{
		uint8 MaxLevel = 0;
		for (const auto& Tile : InGrid.GetTiles()) MaxLevel = FMath::Max(MaxLevel, Tile.Height);
		FinalizeNavigation(Layout.GetWorldBounds(MaxLevel).ExpandBy(Layout.TileSize));
	}

	const auto Ms = TileVisualGridPrivate::MsSince(Work.Start);
	UE_LOG(LogTileVisualGrid, Log, TEXT("Built %d chunks around (%.0f, %.0f) in %.1f ms, %d drawn, longest step %.1f ms"),
		Work.Chunks.Num(), Work.Focus.X, Work.Focus.Y, Ms, Chunks.Num(), Work.LongestStepMs);
	if (Work.NumFarPatches > 0)
	{
		int32 Triangles = 0;
		uint64 Bytes = 0;
		for (const auto& [Patch, Component] : FarPatches)
		{
			for (int32 Index = 0; Index < Component->GetNumSections(); ++Index)
			{
				const auto* Section = Component->GetProcMeshSection(Index);
				Triangles += Section->ProcIndexBuffer.Num() / FTileTerrainMesh::IndicesPerTriangle;
				Bytes += Section->ProcVertexBuffer.GetAllocatedSize() + Section->ProcIndexBuffer.GetAllocatedSize();
			}
		}
		UE_LOG(LogTileVisualGrid, Display, TEXT("Far terrain %dx%d: %d patches, %d triangles, %.2f MiB CPU mesh buffers"),
			Layout.Size.X, Layout.Size.Y, FarPatches.Num(), Triangles, Bytes / 1048576.0);
	}
	LogDrawnChunks(bStreamChunks ? TEXT("around the focus") : TEXT("for the whole map"), Ms / TileVisualGridPrivate::MillisecondsPerSecond);
}

bool ATileVisualGrid::TickStreaming(float DeltaSeconds)
{
	const auto* World = TileWorld.Get();
	if (bStreamChunks && !Rebuild && World && World->HasTiles() && GetWorld() && !GetWorld()->bIsTearingDown)
	{
		UpdateStreaming();
		CheckLateCollision();
	}
	return true;
}

void ATileVisualGrid::CheckLateCollision()
{
	TerrainAwaitingCollision.RemoveAll([](const TWeakObjectPtr<UProceduralMeshComponent>& InTerrain)
	{
		UProceduralMeshComponent* Terrain = InTerrain.Get();
		if (!Terrain) return true;
		if (!TileVisualGridPrivate::HasCollision(*Terrain)) return false;

		// The navigation keeps the geometry it read from the component when it first built there, which
		// was before the collision was cooked: have it read the component again, which also rebuilds there.
		FNavigationSystem::UpdateComponentData(*Terrain);
		return true;
	});
}

void ATileVisualGrid::RequestAssets()
{
	if (!TilesVisualSet || (AssetsHandle.IsValid() && AssetsHandle->IsActive())) return;

	// The smooth terrain draws no tile or slope pieces; switching back (CFG.Terrain.Smooth 0) loads them on the spot.
	TArray<FSoftObjectPath> Paths;
	TilesVisualSet->GetAssetPaths(Paths, /*bInWithPieceMeshes*/ !UTerrainSettings::UseSmoothTerrain());
	const auto* Settings = GetDefault<UTerrainSettings>();
	for (const auto& Path : { Settings->TerrainMaterial.ToSoftObjectPath(), Settings->WaterMaterial.ToSoftObjectPath() })
	{
		if (UTerrainSettings::UseSmoothTerrain() && !Path.IsNull()) Paths.AddUnique(Path);
	}
	if (Paths.IsEmpty()) return;

	// AsyncLoadHighPriority: the first chunks need this art a few seconds from now.
	AssetsHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths, FStreamableDelegate(), FStreamableManager::AsyncLoadHighPriority);
	UE_LOG(LogTileVisualGrid, Verbose, TEXT("'%s': Loading %d tile meshes and materials in the background"), *GetNameSafe(this), Paths.Num());
}

void ATileVisualGrid::BeginDestroy()
{
	if (StreamingTicker.IsValid())
	{
		FTSTicker::RemoveTicker(StreamingTicker);
		StreamingTicker.Reset();
	}
	Super::BeginDestroy();
}

void ATileVisualGrid::LogDrawnChunks(const TCHAR* InWhat, double InBuildSeconds) const
{
	// What the map costs to draw: components are draw calls per mesh, instances the triangles' multiplier.
	int32 Components = 0;
	int32 Instances = 0;
	TArray<UHierarchicalInstancedStaticMeshComponent*> All;
	GetComponents(All);
	for (const UHierarchicalInstancedStaticMeshComponent* Component : All)
	{
		++Components;
		Instances += Component->GetInstanceCount();
	}

	int32 TerrainMeshes = 0;
	int32 TerrainTriangles = 0;
	for (const auto& [Coordinate, Chunk] : Chunks)
	{
		if (!Chunk.Terrain) continue;
		++TerrainMeshes;
		for (int32 Section = 0; Section < Chunk.Terrain->GetNumSections(); ++Section)
		{
			if (const FProcMeshSection* Data = Chunk.Terrain->GetProcMeshSection(Section))
			{
				TerrainTriangles += Data->ProcIndexBuffer.Num() / FTileTerrainMesh::IndicesPerTriangle;
			}
		}
	}
	UE_LOG(LogTileVisualGrid, Display, TEXT("Drew %d chunks %s: %d components, %d instances, %d terrain meshes with %d triangles, in %.3f s"),
		Chunks.Num(), InWhat, Components, Instances, TerrainMeshes, TerrainTriangles, InBuildSeconds);
}

FVector ATileVisualGrid::GetFocus() const
{
	auto* World = GetWorld();
	if (World && World->IsGameWorld())
	{
		if (const APlayerController* Player = World->GetFirstPlayerController())
		{
			if (const APawn* Pawn = Player->GetPawn()) return Pawn->GetActorLocation();
		}
		if (StartFocus) return *StartFocus;
		if (const AActor* Start = UGameplayStatics::GetActorOfClass(this, APlayerStart::StaticClass()))
		{
			return Start->GetActorLocation();
		}
	}
	if (bHasViewFocus) return ViewFocus;
	if (World && !World->ViewLocationsRenderedLastFrame.IsEmpty()) return World->ViewLocationsRenderedLastFrame[0];

	const auto* Tiles = TileWorld.Get();
	return Tiles && Tiles->HasTiles() ? Tiles->GetGrid().GetLayout().GetWorldBounds(0).GetCenter() : FVector::ZeroVector;
}

double ATileVisualGrid::GetChunkDistance(const FTileGrid& InGrid, const FIntPoint& InChunk, const FVector& InPoint) const
{
	const auto& Layout = InGrid.GetLayout();
	const auto First = FIntPoint(InChunk.X * ChunkSize, InChunk.Y * ChunkSize);
	const auto Last = FIntPoint(FMath::Min(First.X + ChunkSize, Layout.Size.X) - 1, FMath::Min(First.Y + ChunkSize, Layout.Size.Y) - 1);
	const auto HalfTile = Layout.TileSize * 0.5;
	const auto Min = Layout.TileCenter(First, 0) - FVector(HalfTile, HalfTile, 0.0);
	const auto Max = Layout.TileCenter(Last, 0) + FVector(HalfTile, HalfTile, 0.0);

	const auto DX = FMath::Max3(Min.X - InPoint.X, 0.0, InPoint.X - Max.X);
	const auto DY = FMath::Max3(Min.Y - InPoint.Y, 0.0, InPoint.Y - Max.Y);
	return FMath::Sqrt(DX * DX + DY * DY);
}

double ATileVisualGrid::GetMustBuildDistance(const FTileGrid& InGrid) const
{
	return InGrid.GetLayout().TileSize * ChunkSize * 0.5;
}

TArray<TPair<double, FIntPoint>> ATileVisualGrid::FindMissingChunks(const FTileGrid& InGrid, const FVector& InFocus) const
{
	const auto& Layout = InGrid.GetLayout();
	const auto ChunkLength = Layout.TileSize * ChunkSize;
	const auto NumChunks = FIntPoint((Layout.Size.X + ChunkSize - 1) / ChunkSize, (Layout.Size.Y + ChunkSize - 1) / ChunkSize);
	const int32 Reach = FMath::CeilToInt32(StreamRadius / ChunkLength) + 1;
	const auto FocusChunk = FIntPoint(
		FMath::Clamp(FMath::FloorToInt32((InFocus.X - Layout.Origin.X) / ChunkLength), 0, NumChunks.X - 1),
		FMath::Clamp(FMath::FloorToInt32((InFocus.Y - Layout.Origin.Y) / ChunkLength), 0, NumChunks.Y - 1));

	TArray<TPair<double, FIntPoint>> Missing;
	for (int32 CY = FMath::Max(0, FocusChunk.Y - Reach); CY <= FMath::Min(NumChunks.Y - 1, FocusChunk.Y + Reach); ++CY)
	{
		for (int32 CX = FMath::Max(0, FocusChunk.X - Reach); CX <= FMath::Min(NumChunks.X - 1, FocusChunk.X + Reach); ++CX)
		{
			const auto Chunk = FIntPoint(CX, CY);
			if (Chunks.Contains(Chunk)) continue;
			const auto Distance = GetChunkDistance(InGrid, Chunk, InFocus);
			if (Distance <= StreamRadius) Missing.Emplace(Distance, Chunk);
		}
	}
	Missing.Sort([](const TPair<double, FIntPoint>& A, const TPair<double, FIntPoint>& B) { return A.Key < B.Key; });
	return Missing;
}

bool ATileVisualGrid::IsSettled() const
{
	const auto* World = TileWorld.Get();
	if (!World || !World->HasTiles() || !TilesVisualSet || !bStreamChunks) return true;
	const auto& Grid = World->GetGrid();
	const auto Focus = GetFocus();
	return !Rebuild && MeshesInWork.IsEmpty() && FindMissingChunks(Grid, Focus).IsEmpty() && IsSolidAround(Focus);
}

bool ATileVisualGrid::IsSolidAround(const FVector& InPoint) const
{
	const auto* World = TileWorld.Get();
	if (!World || !World->HasTiles()) return false;
	const auto& Grid = World->GetGrid();
	const auto MustBuildDistance = GetMustBuildDistance(Grid);
	for (const auto& [Distance, Chunk] : FindMissingChunks(Grid, InPoint))
	{
		if (Distance <= MustBuildDistance) return false;
	}
	for (const auto& [Coordinate, Chunk] : Chunks)
	{
		if (!Chunk.Terrain || GetChunkDistance(Grid, Coordinate, InPoint) > MustBuildDistance) continue;
		if (!TileVisualGridPrivate::HasCollision(*Chunk.Terrain)) return false;
	}
	return true;
}

UProceduralMeshComponent* ATileVisualGrid::FindTerrain(const FIntPoint& InChunk) const
{
	const auto* Chunk = Chunks.Find(InChunk);
	return Chunk ? Chunk->Terrain : nullptr;
}

void ATileVisualGrid::UpdateStreaming()
{
	using namespace TileVisualGridPrivate;
	const auto* World = TileWorld.Get();
	if (!World || !World->HasTiles() || !TilesVisualSet) return;

	const auto Start = FPlatformTime::Seconds();
	const auto Budget = LoadingBudgetMs.Get(BuildBudgetMs);
	const FTileGrid& Grid = World->GetGrid();
	const auto Focus = GetFocus();
	const auto Missing = FindMissingChunks(Grid, Focus);

	FBox DirtyArea(ForceInit);
	int32 Built = 0;
	if (UTerrainSettings::UseSmoothTerrain())
	{
		CookCollisionAround(Grid, Focus);
		Built = ShowFinishedChunks(Grid, Focus, Missing, Start, Budget, DirtyArea);
	}
	else
	{
		// The pieces are built whole on this thread: the nearest now, whatever the budget, then what fits.
		MeshesInWork.Reset();
		for (const auto& [Distance, Chunk] : Missing)
		{
			if (Built > 0 && Distance > GetMustBuildDistance(Grid) && MsSince(Start) >= Budget) break;
			BuildChunk(Grid, Chunk);
			DirtyArea += GetChunkBounds(Grid, Chunk);
			++Built;
		}
	}

	// Drop chunks that fell far behind. They can wait for a frame with time to spare.
	TArray<FIntPoint> Loaded;
	Chunks.GetKeys(Loaded);
	int32 Dropped = 0;
	for (const auto& Chunk : Loaded)
	{
		if (GetChunkDistance(Grid, Chunk, Focus) <= StreamRadius * UnloadMargin) continue;
		if (Built + Dropped > 0 && MsSince(Start) >= Budget) break;
		DirtyArea += GetChunkBounds(Grid, Chunk);
		DestroyChunk(Chunk);
		if (bRegions) MarkFarPatches(Chunk);
		++Dropped;
	}
	if (Dropped > 0)
	{
		UE_LOG(LogTileVisualGrid, Log, TEXT("Dropped %d chunks far from (%.0f, %.0f)"), Dropped, Focus.X, Focus.Y);
	}

	// In the same frame, or there would be a hole where a chunk was dropped.
	if (bRegions) UpdateFarTerrain(Grid);
	if (DirtyArea.IsValid) FinalizeNavigation(DirtyArea);
	if (Built == 0) return;
	UE_LOG(LogTileVisualGrid, Log, TEXT("Built %d chunks around (%.0f, %.0f) in %.1f ms, %d drawn"),
		Built, Focus.X, Focus.Y, MsSince(Start), Chunks.Num());
}

void ATileVisualGrid::CookCollisionAround(const FTileGrid& InGrid, const FVector& InFocus)
{
	// A chunk drawn at the edge of the range may still be cooking when the player lands on it (a save loaded in play).
	const auto MustBuildDistance = GetMustBuildDistance(InGrid);
	for (const auto& [Coordinate, Chunk] : Chunks)
	{
		auto* Terrain = Chunk.Terrain;
		if (!Terrain || !Terrain->bUseAsyncCooking || TileVisualGridPrivate::HasCollision(*Terrain)) continue;
		if (GetChunkDistance(InGrid, Coordinate, InFocus) > MustBuildDistance) continue;

		// Clearing the (unused) convex shapes is the public way to cook again; without async it cooks now.
		Terrain->bUseAsyncCooking = false;
		Terrain->ClearCollisionConvexMeshes();
		UE_LOG(LogTileVisualGrid, Log, TEXT("Cooked the collision of chunk (%d, %d) at once, the focus reached it first"), Coordinate.X, Coordinate.Y);
	}
}

int32 ATileVisualGrid::ShowFinishedChunks(const FTileGrid& InGrid, const FVector& InFocus, const TArray<TPair<double, FIntPoint>>& InMissing,
	double InStart, double InBudgetMs, FBox& OutDirtyArea)
{
	using namespace TileVisualGridPrivate;
	if (InMissing.IsEmpty() && MeshesInWork.IsEmpty()) return 0;

	// Forget what the player has left behind before it was finished.
	for (auto It = MeshesInWork.CreateIterator(); It; ++It)
	{
		if (!Chunks.Contains(It.Key()) && GetChunkDistance(InGrid, It.Key(), InFocus) > StreamRadius * UnloadMargin) It.RemoveCurrent();
	}

	const auto MustBuildDistance = GetMustBuildDistance(InGrid);
	const int32 MaxMeshes = LoadingBudgetMs ? GetMaxMeshesInLoading() : MaxMeshesInPlay;
	const auto Priority = LoadingBudgetMs ? UE::Tasks::ETaskPriority::Normal : UE::Tasks::ETaskPriority::BackgroundNormal;
	TOptional<FTileTerrainPalette> Palette;
	for (const auto& [Distance, Chunk] : InMissing)
	{
		if (MeshesInWork.Contains(Chunk)) continue;
		const auto bMustBuild = Distance <= MustBuildDistance;
		if (!bMustBuild && MeshesInWork.Num() >= MaxMeshes) break;
		if (!Palette) Palette = MakeTerrainPalette();
		StartMesh(InGrid, Chunk, *Palette, bMustBuild ? UE::Tasks::ETaskPriority::High : Priority);
	}

	int32 Shown = 0;
	const auto Show = [&](const FIntPoint& InChunk, bool bInCollisionLater)
	{
		if (ShowMesh(InGrid, InChunk, bInCollisionLater)) OutDirtyArea += GetChunkBounds(InGrid, InChunk);
		if (bRegions) MarkFarPatches(InChunk);
		++Shown;
	};

	// The ground under the focus and right around it is built now, whatever the budget.
	for (const auto& [Distance, Chunk] : InMissing)
	{
		if (Distance > MustBuildDistance) break;
		Show(Chunk, /*bInCollisionLater*/ false);
	}

	// Then changes to drawn chunks, the player is looking at those, then missing chunks from near to far.
	TArray<TPair<double, FIntPoint>> Ready;
	for (const auto& [Chunk, Mesh] : MeshesInWork)
	{
		if (!Mesh.Task.IsCompleted()) continue;
		Ready.Emplace(Chunks.Contains(Chunk) ? -1.0 : GetChunkDistance(InGrid, Chunk, InFocus), Chunk);
	}
	Ready.Sort([](const TPair<double, FIntPoint>& A, const TPair<double, FIntPoint>& B) { return A.Key < B.Key; });
	for (const auto& [Order, Chunk] : Ready)
	{
		if (Shown > 0 && MsSince(InStart) >= InBudgetMs) break;

		// Chunks streamed in at the edge of the range get their collision a few frames late; nothing is
		// near enough to stand on them yet, and cooking it here would cost most of the build.
		Show(Chunk, GetChunkDistance(InGrid, Chunk, InFocus) > MustBuildDistance);
	}
	return Shown;
}

void ATileVisualGrid::StartMesh(const FTileGrid& InGrid, const FIntPoint& InChunk, const FTileTerrainPalette& InPalette, UE::Tasks::ETaskPriority InPriority)
{
	const auto [First, End] = GetChunkTiles(InGrid, InChunk);
	auto Input = TileChunkMesh::MakeInput(InGrid, GetDefault<UTerrainSettings>()->Shape, InPalette, First, End, WaterBankMaxDistance);

	FMeshInWork Mesh;
	Mesh.Task = UE::Tasks::Launch(TEXT("TileChunkMesh"), [Input = MoveTemp(Input)]()
	{
		return TSharedPtr<FTileChunkMesh>(MakeShared<FTileChunkMesh>(TileChunkMesh::Build(Input)));
	}, InPriority);
	MeshesInWork.Add(InChunk, MoveTemp(Mesh));
}

bool ATileVisualGrid::ShowMesh(const FTileGrid& InGrid, const FIntPoint& InChunk, bool bInCollisionLater)
{
	FMeshInWork Work;
	if (!ensure(MeshesInWork.RemoveAndCopyValue(InChunk, Work))) return false;

	const auto Mesh = Work.Task.GetResult();
	const auto bNewShape = ApplyMesh(InGrid, InChunk, MoveTemp(*Mesh), bInCollisionLater);
	if (Work.bOutdated) StartMesh(InGrid, InChunk, MakeTerrainPalette(), UE::Tasks::ETaskPriority::High);
	return bNewShape;
}

void ATileVisualGrid::MarkFarPatches(const FIntPoint& InChunk)
{
	// All eight neighbours can share a vertex with a changed chunk.
	for (int32 Y = FMath::Max(0, InChunk.Y - 1); Y <= InChunk.Y + 1; ++Y)
	{
		for (int32 X = FMath::Max(0, InChunk.X - 1); X <= InChunk.X + 1; ++X)
		{
			DirtyFarPatches.Add(FIntPoint(X, Y) / FarTerrain::ChunksPerPatch);
		}
	}
}

bool ATileVisualGrid::UpdateFarTerrain(const FTileGrid& InGrid, double InBudgetMs)
{
	if (!bStreamChunks || !UTerrainSettings::UseSmoothTerrain() || !TilesVisualSet)
	{
		DirtyFarPatches.Reset();
		return true;
	}
	const auto Start = FPlatformTime::Seconds();
	const int32 Span = ChunkSize * FarTerrain::ChunksPerPatch;
	if (DirtyFarPatches.IsEmpty()) return true;

	const auto* Settings = GetDefault<UTerrainSettings>();
	auto* GroundMaterial = Settings->TerrainMaterial.LoadSynchronous();
	auto* WaterMaterial = Settings->WaterMaterial.LoadSynchronous();
	const auto Palette = MakeTerrainPalette();
	int32 NumPatches = 0;
	for (auto It = DirtyFarPatches.CreateIterator(); It; ++It)
	{
		if (TileVisualGridPrivate::MsSince(Start) >= InBudgetMs) return false;
		const auto Patch = *It;
		It.RemoveCurrent();
		++NumPatches;
		if (!InGrid.Contains(Patch * Span)) continue;
		FProcMeshSection Ground, Water;
		FarTerrain::BuildPatch(InGrid, Settings->Shape, Palette, Chunks, ChunkSize, Patch, Ground, Water);
		auto& Component = FarPatches.FindOrAdd(Patch);
		if (Ground.ProcIndexBuffer.IsEmpty())
		{
			if (Component) Component->DestroyComponent();
			FarPatches.Remove(Patch);
			continue;
		}
		if (!Component)
		{
			Component = NewObject<UProceduralMeshComponent>(this, NAME_None, RF_Transient);
			Component->SetMobility(EComponentMobility::Static);
			Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Component->SetCanEverAffectNavigation(false);
			Component->SetCastShadow(false);
			Component->SetAbsolute(true, true, true);
			Component->SetupAttachment(RootComponent);
			Component->SetMaterial(0, GroundMaterial);
			Component->SetMaterial(1, WaterMaterial);
		}
		Component->SetProcMeshSection(0, Ground);
		if (!Water.ProcIndexBuffer.IsEmpty() || Component->GetNumSections() > 1)
		{
			Component->SetProcMeshSection(1, Water);
		}
		if (!Component->IsRegistered()) Component->RegisterComponent();
	}
	UE_LOG(LogTileVisualGrid, Verbose, TEXT("Far terrain: %d patches in %.1f ms"), NumPatches, TileVisualGridPrivate::MsSince(Start));
	return true;
}

bool ATileVisualGrid::RedrawsInBackground() const
{
	// Tools in the editor expect the change drawn when the call returns.
	return bStreamChunks && UTerrainSettings::UseSmoothTerrain() && TilesVisualSet && GetWorld() && GetWorld()->IsGameWorld();
}

void ATileVisualGrid::RebuildChunks(const TSet<FIntPoint>& InChunks)
{
	const auto* World = TileWorld.Get();
	if (!World || !World->HasTiles()) return;

	const FTileGrid& Grid = World->GetGrid();
	if (RedrawsInBackground())
	{
		if (InChunks.IsEmpty()) return;
		const auto Palette = MakeTerrainPalette();
		for (const auto& Chunk : InChunks)
		{
			// One that is being computed may finish, so quick changes in a row still show step by step.
			if (auto* Mesh = MeshesInWork.Find(Chunk))
			{
				Mesh->bOutdated = true;
			}
			else
			{
				StartMesh(Grid, Chunk, Palette, UE::Tasks::ETaskPriority::High);
			}
		}
		return;
	}

	FBox DirtyArea(ForceInit);
	for (const auto& Chunk : InChunks)
	{
		MeshesInWork.Remove(Chunk);
		DestroyChunk(Chunk);
		BuildChunk(Grid, Chunk);
		if (bRegions) MarkFarPatches(Chunk);
		DirtyArea += GetChunkBounds(Grid, Chunk);
	}

	if (bRegions) UpdateFarTerrain(Grid);
	if (DirtyArea.IsValid) FinalizeNavigation(DirtyArea);
}

void ATileVisualGrid::ClearAllChunks()
{
	for (auto& Pair : FarPatches) if (Pair.Value) Pair.Value->DestroyComponent();
	FarPatches.Empty();
	DirtyFarPatches.Empty();
	bRegions = false;
	RegionLayout.Reset();
	MeshesInWork.Empty();
	Rebuild.Reset();
	StartFocus.Reset();
	TArray<FIntPoint> ChunkKeys;
	Chunks.GetKeys(ChunkKeys);
	for (const auto& Chunk : ChunkKeys) DestroyChunk(Chunk);
	Chunks.Empty();

	// Older versions kept chunk components in a saved property, so a level saved back then can still
	// contain some. This actor owns no other instanced meshes, so anything left over is stale.
	TArray<UHierarchicalInstancedStaticMeshComponent*> Leftovers;
	GetComponents(Leftovers);
	for (auto* Component : Leftovers)
	{
		if (Component) Component->DestroyComponent();
	}
}

void ATileVisualGrid::BuildChunk(const FTileGrid& InGrid, const FIntPoint& InChunk)
{
	if (!TilesVisualSet)
	{
		UE_LOG(LogTileVisualGrid, Error, TEXT("'%s' Cannot draw tiles: TilesVisualSet is not assigned"), *GetNameSafe(this));
		return;
	}

	const auto& Layout = InGrid.GetLayout();
	const auto [First, End] = GetChunkTiles(InGrid, InChunk);

	// The smooth terrain draws the ground and the water; only the water blockers are still pieces.
	if (UTerrainSettings::UseSmoothTerrain())
	{
		const auto Input = TileChunkMesh::MakeInput(InGrid, GetDefault<UTerrainSettings>()->Shape, MakeTerrainPalette(), First, End, WaterBankMaxDistance);
		ApplyMesh(InGrid, InChunk, TileChunkMesh::Build(Input), /*bInCollisionLater*/ false);
		return;
	}

	// Group the chunk's tiles by the piece they need. The key ignores rotation on purpose (all
	// rotations of a piece share one component), so each tile keeps its own rotation next to it.
	struct FPlacedTile
	{
		FIntPoint Tile;
		int32 Rotation;
		uint8 Slope;
	};
	TMap<FTileVisualKey, TArray<FPlacedTile>> TilesByKey;

	// Slopes the visual set has a piece for, per shape. Edge, OuterCorner and InnerCorner.
	constexpr int32 NumPieceShapes = 3;
	constexpr int32 AllTileNeighborsMask = 0xFF;
	const ETileSlopeShape PieceShapes[NumPieceShapes] = { ETileSlopeShape::Edge, ETileSlopeShape::OuterCorner, ETileSlopeShape::InnerCorner };
	TMap<FTileVisualKey, TArray<FPlacedTile>> SlopePiecesByKey[NumPieceShapes];

	for (int32 Y = First.Y; Y < End.Y; ++Y)
	{
		for (int32 X = First.X; X < End.X; ++X)
		{
			const auto Tile = FIntPoint(X, Y);
			const auto& Data = InGrid.GetTile(Tile);
			if (!Data.IsGenerated()) continue;

			// A slope is drawn with the plain centre piece's material: edge pieces would not line up with it.
			auto Key = Data.IsSlope()
				? FTileNeighborResolver::Resolve(Data.Type, AllTileNeighborsMask)
				: FTileNeighborResolver::Resolve(Data.Type, FTileNeighborResolver::ComputeSameTypeMask(InGrid, Tile));
			Key.bWatered = Data.IsWet();

			auto* Group = &TilesByKey;
			if (Data.IsSlope())
			{
				FIntPoint MeshFacing;
				const auto Shape = TileData::GetSlopeShape(Data.Slope);
				for (int32 PieceIndex = 0; PieceIndex < NumPieceShapes; ++PieceIndex)
				{
					if (PieceShapes[PieceIndex] == Shape && TilesVisualSet->GetSlopeMesh(Shape, MeshFacing))
					{
						Group = &SlopePiecesByKey[PieceIndex];
					}
				}

				// An inner corner without its own piece: two edge pieces rising to its two raised edges.
				// Together they are solid and close the corner's sides, so no gap opens under it.
				if (Group == &TilesByKey && Shape == ETileSlopeShape::InnerCorner && TilesVisualSet->GetSlopeMesh(ETileSlopeShape::Edge, MeshFacing))
				{
					const auto LowCorner = TileData::GetSlopeFacing(Data.Slope);
					auto& Edges = SlopePiecesByKey[0].FindOrAdd(Key);
					Edges.Add({ Tile, Key.Rotation, TileData::MakeEdgeSlope(FIntPoint(-LowCorner.X, 0)) });
					Edges.Add({ Tile, Key.Rotation, TileData::MakeEdgeSlope(FIntPoint(0, -LowCorner.Y)) });
					continue;
				}
			}
			Group->FindOrAdd(Key).Add({ Tile, Key.Rotation, Data.Slope });
		}
	}

	auto& Chunk = Chunks.FindOrAdd(InChunk);
	Chunk.ChunkCoordinate = InChunk;

	// Computed on the first water component, so chunks without water pay nothing.
	TOptional<FTileWaterBankField> WaterBanks;

	for (const auto& [Key, Tiles] : TilesByKey)
	{
		const UTileTypeVisualData* const* TypeVisualsPtr = TilesVisualSet->TileTypeVisuals.Find(Key.TileType);
		const UTileTypeVisualData* TypeVisuals = TypeVisualsPtr ? *TypeVisualsPtr : nullptr;
		const auto* Variant = TypeVisuals ? TypeVisuals->FindVisualVariantOrFallback(Key) : nullptr;
		UStaticMesh* VariantMesh = Variant ? Variant->GetMesh() : nullptr;
		if (!VariantMesh)
		{
			UE_LOG(LogTileVisualGrid, Warning, TEXT("'%s' Has no mesh for tile type %s, %d tiles are not drawn"),
				*GetNameSafe(TilesVisualSet), *UEnum::GetValueAsString(Key.TileType), Tiles.Num());
			continue;
		}

		// Place the mesh so the centre of its bounds sits on the tile centre and its top is flush with
		// the tile's level. Works whatever the mesh pivot is (centred plane, corner pivot, cube).
		const auto MeshBounds = VariantMesh->GetBoundingBox();
		const auto MeshAnchor = FVector(MeshBounds.GetCenter().X, MeshBounds.GetCenter().Y, MeshBounds.Max.Z);

		TArray<FTransform> Transforms;
		Transforms.Reserve(Tiles.Num());
		for (const auto& Placed : Tiles)
		{
			const uint8 Level = InGrid.GetTile(Placed.Tile).Height;

			// A slope without a piece: tilt the tile for an edge, otherwise draw it flat, an inner
			// corner (mostly high) on the level above.
			const auto Shape = TileData::GetSlopeShape(Placed.Slope);
			if (Shape == ETileSlopeShape::Edge)
			{
				Transforms.Add(TileCliffs::MakeTiltedTileTransform(Layout, Placed.Tile, Level, TileData::GetSlopeFacing(Placed.Slope), MeshBounds));
				continue;
			}

			const auto Rotation = FQuat(FRotator(0.f, static_cast<float>(Placed.Rotation), 0.f));
			const auto TileCenter = Layout.TileCenter(Placed.Tile, Shape == ETileSlopeShape::InnerCorner ? Level + 1 : Level);
			Transforms.Emplace(Rotation, TileCenter - Rotation.RotateVector(MeshAnchor));
		}

		const auto BaseName = FString::Printf(TEXT("Chunk_X%d_Y%d_%s_%s%s"),
			InChunk.X, InChunk.Y,
			*UEnum::GetValueAsString(Key.TileType),
			*UEnum::GetValueAsString(Key.VisualPositionType),
			Key.bWatered ? TEXT("_Watered") : TEXT(""));

		auto* Component = CreateChunkComponent(BaseName, VariantMesh, Variant->GetMaterial(Key.bWatered));
		if (Key.TileType == ETileType::Water)
		{
			// Water is a type of its own, so its components are its own and other tiles carry no extra data.
			if (!WaterBanks.IsSet())
			{
				WaterBanks = FTileWaterBankField::Compute(InGrid, First, End, WaterBankMaxDistance);
			}
			Component->SetNumCustomDataFloats(FTileWaterBankField::NumCustomDataFloats);
			Component->AddInstances(Transforms, /*bShouldReturnIndices*/ false, /*bWorldSpace*/ true);

			// One transform was added per tile, in order, so instance i is Tiles[i].
			float CustomData[FTileWaterBankField::NumCustomDataFloats];
			for (int32 Index = 0; Index < Tiles.Num(); ++Index)
			{
				WaterBanks->MakeCustomData(InGrid, Tiles[Index].Tile, CustomData);
				Component->SetCustomData(Index, MakeArrayView(CustomData), /*bMarkRenderStateDirty*/ false);
			}
			Component->MarkRenderStateDirty();
		}
		else if (TilePuddles::GetTypeCapacity(Key.TileType) > 0.f)
		{
			// Bare ground gets how much rain water it holds, for the puddles of the tile material. Other
			// types carry nothing: without custom data the material reads 0 and draws no puddles.
			Component->SetNumCustomDataFloats(TilePuddles::NumCustomDataFloats);
			Component->AddInstances(Transforms, /*bShouldReturnIndices*/ false, /*bWorldSpace*/ true);

			float CustomData[TilePuddles::NumCustomDataFloats];
			for (int32 Index = 0; Index < Tiles.Num(); ++Index)
			{
				TilePuddles::MakeCustomData(InGrid, Tiles[Index].Tile, CustomData);
				Component->SetCustomData(Index, MakeArrayView(CustomData), /*bMarkRenderStateDirty*/ false);
			}
			Component->MarkRenderStateDirty();
		}
		else
		{
			Component->AddInstances(Transforms, /*bShouldReturnIndices*/ false, /*bWorldSpace*/ true);
		}

		Chunk.Meshes.Add(Key, Component);
	}

	// Slope pieces: the shape's mesh, painted like the tile type it belongs to.
	const TCHAR* PieceNames[NumPieceShapes] = { TEXT("SlopeEdge"), TEXT("SlopeOuter"), TEXT("SlopeInner") };
	for (int32 PieceIndex = 0; PieceIndex < NumPieceShapes; ++PieceIndex)
	{
		FIntPoint MeshFacing;
		auto* PieceMesh = TilesVisualSet->GetSlopeMesh(PieceShapes[PieceIndex], MeshFacing);
		if (!PieceMesh) continue;
		const auto MeshBounds = PieceMesh->GetBoundingBox();

		for (const auto& [Key, Tiles] : SlopePiecesByKey[PieceIndex])
		{
			const UTileTypeVisualData* const* TypeVisualsPtr = TilesVisualSet->TileTypeVisuals.Find(Key.TileType);
			const auto* Variant = TypeVisualsPtr && *TypeVisualsPtr ? (*TypeVisualsPtr)->FindVisualVariantOrFallback(Key) : nullptr;

			TArray<FTransform> Transforms;
			Transforms.Reserve(Tiles.Num());
			for (const auto& Placed : Tiles)
			{
				Transforms.Add(TileCliffs::MakeSlopePieceTransform(Layout, Placed.Tile, InGrid.GetTile(Placed.Tile).Height,
					TileData::GetSlopeFacing(Placed.Slope), MeshBounds, MeshFacing));
			}

			const auto BaseName = FString::Printf(TEXT("Chunk_X%d_Y%d_%s_%s%s"),
				InChunk.X, InChunk.Y, *UEnum::GetValueAsString(Key.TileType), PieceNames[PieceIndex], Key.bWatered ? TEXT("_Watered") : TEXT(""));
			auto* Component = CreateChunkComponent(BaseName, PieceMesh, Variant ? Variant->GetMaterial(Key.bWatered) : nullptr);
			Component->AddInstances(Transforms, /*bShouldReturnIndices*/ false, /*bWorldSpace*/ true);

			Chunk.Slopes.Add(Component);
		}
	}

	BuildChunkCliffs(InGrid, InChunk, First, End);
	BuildChunkWaterBlockers(InGrid, InChunk, First, End);
}

FTileTerrainPalette ATileVisualGrid::MakeTerrainPalette() const
{
	auto Palette = ReadTerrainPalette(*TilesVisualSet);
	Palette.bRegions = bRegions;
	Palette.Regions = RegionLayout;
	return Palette;
}

FTileTerrainPalette ATileVisualGrid::ReadTerrainPalette(const UTilesVisualDataSet& InVisuals)
{
	const FName Parameter = GetDefault<UTerrainSettings>()->ColorParameter;
	const auto ReadColor = [Parameter](const UMaterialInterface* InMaterial, FLinearColor& OutColor)
	{
		FLinearColor Color;
		if (!InMaterial || !InMaterial->GetVectorParameterValue(FHashedMaterialParameterInfo(Parameter), Color))
		{
			return false;
		}
		OutColor = Color;
		return true;
	};

	FTileTerrainPalette Palette;
	for (const auto Type : TEnumRange<ETileType>())
	{
		const int32 Index = static_cast<int32>(Type);
		const UTileTypeVisualData* const* VisualsPtr = InVisuals.TileTypeVisuals.Find(Type);
		FTileVisualKey Key;
		Key.TileType = Type;
		const auto* Variant = VisualsPtr && *VisualsPtr ? (*VisualsPtr)->FindVisualVariantOrFallback(Key) : nullptr;
		if (!Variant || !ReadColor(Variant->GetMaterial(false), Palette.Types[Index]))
		{
			UE_LOG(LogTileVisualGrid, Warning, TEXT("'%s' No '%s' colour for tile type %s, the terrain paints it grey"),
				*GetNameSafe(&InVisuals), *Parameter.ToString(), *UEnum::GetValueAsString(Type));
		}
		if (!Variant || !ReadColor(Variant->GetMaterial(true), Palette.WateredTypes[Index]))
		{
			Palette.WateredTypes[Index] = Palette.Types[Index];
		}
	}
	ReadColor(InVisuals.GetCliffMaterial(), Palette.Cliff);

	// Only the shore's slope under the water shows: wet, darker sand.
	constexpr float WaterBedSandTintScale = 0.7f;
	Palette.WaterBed = Palette.Types[static_cast<int32>(ETileType::Sand)] * WaterBedSandTintScale;
	Palette.WaterBed.A = 1.f;
	return Palette;
}

bool ATileVisualGrid::ApplyMesh(const FTileGrid& InGrid, const FIntPoint& InChunk, FTileChunkMesh&& InMesh, bool bInCollisionLater)
{
	const auto Start = FPlatformTime::Seconds();
	if (const auto* Drawn = Chunks.Find(InChunk))
	{
		// Tilling and watering only repaint the ground: keep the component, its collision and the navigation.
		auto* Ground = Drawn->Terrain ? Drawn->Terrain->GetProcMeshSection(0) : nullptr;
		auto* Water = Drawn->Terrain ? Drawn->Terrain->GetProcMeshSection(1) : nullptr;
		if (Ground && Water && TileChunkMesh::HasSameShape(*Ground, InMesh.Ground) && TileChunkMesh::HasSameShape(*Water, InMesh.Water))
		{
			Ground->ProcVertexBuffer = MoveTemp(InMesh.Ground.ProcVertexBuffer);
			Water->ProcVertexBuffer = MoveTemp(InMesh.Water.ProcVertexBuffer);
			Drawn->Terrain->MarkRenderStateDirty();
			UE_LOG(LogTileVisualGrid, Verbose, TEXT("Repainted chunk (%d, %d) in %.1f ms"), InChunk.X, InChunk.Y, TileVisualGridPrivate::MsSince(Start));
			return false;
		}
		DestroyChunk(InChunk);
	}

	// Also for a chunk without ground (no generated tiles), so it does not count as missing.
	Chunks.FindOrAdd(InChunk).ChunkCoordinate = InChunk;
	const auto [First, End] = GetChunkTiles(InGrid, InChunk);
	if (InMesh.Ground.ProcIndexBuffer.IsEmpty())
	{
		BuildChunkWaterBlockers(InGrid, InChunk, First, End);
		return true;
	}

	const auto* Settings = GetDefault<UTerrainSettings>();
	auto* Material = Settings->TerrainMaterial.LoadSynchronous();
	if (!Material)
	{
		UE_LOG(LogTileVisualGrid, Warning, TEXT("No terrain material (Project Settings > Game > Terrain), chunk (%d, %d) uses the default material"), InChunk.X, InChunk.Y);
	}
	auto* WaterMaterial = Settings->WaterMaterial.LoadSynchronous();

	const auto UniqueName = MakeUniqueObjectName(this, UProceduralMeshComponent::StaticClass(), *FString::Printf(TEXT("Chunk_X%d_Y%d_Terrain"), InChunk.X, InChunk.Y));
	auto* Component = NewObject<UProceduralMeshComponent>(this, UniqueName, RF_Transient);

	// Like the instanced pieces: blocks everything, carries the navmesh, positions are in world space.
	Component->SetMobility(EComponentMobility::Static);
	Component->SetCollisionProfileName(TEXT("BlockAll"), true);
	Component->SetCollisionResponseToChannel(CFGCollision::Ground, ECR_Block);
	Component->SetCanEverAffectNavigation(true);
	Component->bUseComplexAsSimpleCollision = true;
	Component->bUseAsyncCooking = bInCollisionLater;
	Component->SetUsingAbsoluteLocation(true);
	Component->SetUsingAbsoluteRotation(true);
	Component->SetUsingAbsoluteScale(true);
	Component->SetupAttachment(RootComponent);
	Component->SetRelativeTransform(FTransform::Identity);

	// Section 0 the ground, section 1 the water, which may be empty. Setting a section copies it and cooks
	// the collision of all of them. So make room first, while there is nothing to cook, move the big
	// ground in without a copy, and let the water's section cook it.
	const int32 NumIndices = InMesh.Ground.ProcIndexBuffer.Num() + InMesh.Water.ProcIndexBuffer.Num();
	const int32 NumTriangles = NumIndices / FTileTerrainMesh::IndicesPerTriangle;
	Component->SetProcMeshSection(1, FProcMeshSection());
	*Component->GetProcMeshSection(0) = MoveTemp(InMesh.Ground);
	Component->SetProcMeshSection(1, InMesh.Water);
	if (Material) Component->SetMaterial(0, Material);
	if (WaterMaterial) Component->SetMaterial(1, WaterMaterial);
	Component->RegisterComponent();
	UE_LOG(LogTileVisualGrid, Verbose, TEXT("Terrain of chunk (%d, %d): component and collision %.1f ms, %d triangles"),
		InChunk.X, InChunk.Y, TileVisualGridPrivate::MsSince(Start), NumTriangles);

	Chunks.FindChecked(InChunk).Terrain = Component;
	if (bInCollisionLater) TerrainAwaitingCollision.Add(Component);
	BuildChunkWaterBlockers(InGrid, InChunk, First, End);
	return true;
}

void ATileVisualGrid::BuildChunkWaterBlockers(const FTileGrid& InGrid, const FIntPoint& InChunk, const FIntPoint& InFirst, const FIntPoint& InEnd)
{
	// Tall enough that a character on a bank can neither step nor jump in.
	constexpr int32 BlockerLevels = 3;

	const auto& Layout = InGrid.GetLayout();
	TArray<FIntPoint> WaterTiles;
	for (int32 Y = InFirst.Y; Y < InEnd.Y; ++Y)
	{
		for (int32 X = InFirst.X; X < InEnd.X; ++X)
		{
			const FIntPoint Tile(X, Y);
			if (InGrid.GetTile(Tile).IsWater() && !OpenWater.Contains(Tile)) WaterTiles.Add(Tile);
		}
	}
	if (WaterTiles.IsEmpty()) return;

	// Any box works; the cliff mesh is one the visual set already has.
	auto* Mesh = TilesVisualSet->GetCliffMesh();
	if (!Mesh)
	{
		UE_LOG(LogTileVisualGrid, Warning, TEXT("'%s' Has no cliff mesh, water in chunk (%d, %d) can be walked on"),
			*GetNameSafe(TilesVisualSet), InChunk.X, InChunk.Y);
		return;
	}

	const auto MeshBounds = Mesh->GetBoundingBox();
	TArray<FTransform> Transforms;
	Transforms.Reserve(WaterTiles.Num());
	for (const FIntPoint& Tile : WaterTiles)
	{
		const int32 Level = InGrid.GetTile(Tile).Height;
		Transforms.Add(TileCliffs::MakeColumnTransform(Layout, Tile, Level, Level + BlockerLevels, MeshBounds));
	}

	const auto Start = FPlatformTime::Seconds();
	auto* Component = CreateChunkComponent(
		FString::Printf(TEXT("Chunk_X%d_Y%d_WaterBlockers"), InChunk.X, InChunk.Y), Mesh, nullptr);

	// Only characters collide; traces (clicks, camera) and everything else pass through.
	Component->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Component->SetCollisionResponseToAllChannels(ECR_Ignore);
	Component->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	Component->SetVisibility(false);
	Component->SetHiddenInGame(true);
	Component->SetCastShadow(false);
	Component->AddInstances(Transforms, /*bShouldReturnIndices*/ false, /*bWorldSpace*/ true);

	Chunks.FindOrAdd(InChunk).WaterBlockers = Component;
	UE_LOG(LogTileVisualGrid, Verbose, TEXT("Water blockers of chunk (%d, %d): %d boxes in %.1f ms"),
		InChunk.X, InChunk.Y, Transforms.Num(), TileVisualGridPrivate::MsSince(Start));
}

void ATileVisualGrid::BuildChunkCliffs(const FTileGrid& InGrid, const FIntPoint& InChunk, const FIntPoint& InFirst, const FIntPoint& InEnd)
{
	TArray<FTileCliffFace> Faces;
	TileCliffs::CollectFaces(InGrid, InFirst, InEnd, Faces);
	if (Faces.IsEmpty()) return;

	auto* Mesh = TilesVisualSet->GetCliffMesh();
	if (!Mesh)
	{
		UE_LOG(LogTileVisualGrid, Warning, TEXT("'%s' Has no cliff mesh, %d cliff sides in chunk (%d, %d) are not drawn"),
			*GetNameSafe(TilesVisualSet), Faces.Num(), InChunk.X, InChunk.Y);
		return;
	}

	const auto& Layout = InGrid.GetLayout();
	const auto MeshBounds = Mesh->GetBoundingBox();
	const double Thickness = Layout.TileSize * TilesVisualSet->CliffThickness;

	TArray<FTransform> Transforms;
	Transforms.Reserve(Faces.Num());
	for (const auto& Face : Faces)
	{
		Transforms.Add(TileCliffs::MakeWallTransform(Layout, Face, MeshBounds, Thickness));
	}

	auto* Component = CreateChunkComponent(
		FString::Printf(TEXT("Chunk_X%d_Y%d_Cliffs"), InChunk.X, InChunk.Y), Mesh, TilesVisualSet->GetCliffMaterial());
	Component->AddInstances(Transforms, /*bShouldReturnIndices*/ false, /*bWorldSpace*/ true);

	Chunks.FindOrAdd(InChunk).Cliffs = Component;
}

UHierarchicalInstancedStaticMeshComponent* ATileVisualGrid::CreateChunkComponent(const FString& InBaseName, UStaticMesh* InMesh, UMaterialInterface* InMaterial)
{
	// A destroyed component keeps its name until garbage collection, so ask for a unique one.
	const auto UniqueName = MakeUniqueObjectName(this, UHierarchicalInstancedStaticMeshComponent::StaticClass(), FName(*InBaseName));
	auto* Component = NewObject<UHierarchicalInstancedStaticMeshComponent>(this, UniqueName, RF_Transient);

	// Configure everything before registering, so render and physics state are created once.
	Component->SetMobility(EComponentMobility::Static);
	Component->SetCollisionProfileName(TEXT("BlockAll"), true);
	// Clicks find the ground through trees and rocks on the Ground channel (D39).
	Component->SetCollisionResponseToChannel(CFGCollision::Ground, ECR_Block);
	Component->SetCanEverAffectNavigation(true);
	Component->SetStaticMesh(InMesh);
	if (InMaterial) Component->SetMaterial(0, InMaterial);

	// Instance transforms are in world space: the tile layout, not this actor, decides where tiles are.
	Component->SetUsingAbsoluteLocation(true);
	Component->SetUsingAbsoluteRotation(true);
	Component->SetUsingAbsoluteScale(true);
	Component->SetupAttachment(RootComponent);
	Component->SetRelativeTransform(FTransform::Identity);
	Component->RegisterComponent();
	return Component;
}

void ATileVisualGrid::DestroyChunk(const FIntPoint& InChunk)
{
	auto* Chunk = Chunks.Find(InChunk);
	if (!Chunk) return;

	for (const auto& [Key, Component] : Chunk->Meshes)
	{
		if (Component) Component->DestroyComponent();
	}
	if (Chunk->Cliffs) Chunk->Cliffs->DestroyComponent();
	if (Chunk->WaterBlockers) Chunk->WaterBlockers->DestroyComponent();
	for (auto* Component : Chunk->Slopes)
	{
		if (Component) Component->DestroyComponent();
	}
	if (Chunk->Terrain) Chunk->Terrain->DestroyComponent();
	Chunks.Remove(InChunk);
}

TPair<FIntPoint, FIntPoint> ATileVisualGrid::GetChunkTiles(const FTileGrid& InGrid, const FIntPoint& InChunk) const
{
	const auto First = InChunk * ChunkSize;
	return { First, (First + FIntPoint(ChunkSize, ChunkSize)).ComponentMin(InGrid.GetSize()) };
}

FBox ATileVisualGrid::GetChunkBounds(const FTileGrid& InGrid, const FIntPoint& InChunk) const
{
	const auto& Layout = InGrid.GetLayout();
	const auto First = FIntPoint(InChunk.X * ChunkSize, InChunk.Y * ChunkSize);
	const auto Last = FIntPoint(FMath::Min(First.X + ChunkSize, Layout.Size.X) - 1, FMath::Min(First.Y + ChunkSize, Layout.Size.Y) - 1);

	uint8 MaxLevel = 0;
	for (int32 Y = First.Y; Y <= Last.Y; ++Y)
	{
		for (int32 X = First.X; X <= Last.X; ++X)
		{
			MaxLevel = FMath::Max(MaxLevel, InGrid.GetTile(FIntPoint(X, Y)).Height);
		}
	}

	const auto HalfTile = Layout.TileSize * 0.5;
	FBox Bounds(ForceInit);
	Bounds += Layout.TileCenter(First, 0) - FVector(HalfTile, HalfTile, Layout.LevelHeight);
	Bounds += Layout.TileCenter(Last, MaxLevel) + FVector(HalfTile, HalfTile, Layout.LevelHeight);
	return Bounds;
}

void ATileVisualGrid::FitNavigationBounds(const FTileGrid& InGrid)
{
	auto* Volume = NavMeshBoundsVolume.Get();
	auto* World = GetWorld();
	if (!Volume || !World || !World->IsGameWorld() || !Volume->GetRootComponent()) return;

	uint8 MaxLevel = 0;
	for (const auto& Tile : InGrid.GetTiles()) MaxLevel = FMath::Max(MaxLevel, Tile.Height);
	const auto& Layout = InGrid.GetLayout();
	constexpr int32 NavBoundsTopMarginLevels = 2;
	constexpr double NavBoundsBottomMarginLevels = 2.0;
	auto Wanted = Layout.GetWorldBounds(MaxLevel + NavBoundsTopMarginLevels);
	Wanted.Min.Z = Layout.Origin.Z - NavBoundsBottomMarginLevels * Layout.LevelHeight;

	// The volume's brush, unscaled, from its bounds now: the scale that makes it the wanted size.
	const auto Current = Volume->GetComponentsBoundingBox(/*bNonColliding*/ true);
	const auto Scale = Volume->GetActorScale3D();
	if (!Current.IsValid || Scale.GetMin() <= UE_SMALL_NUMBER) return;
	const auto BrushSize = Current.GetSize() / Scale;
	if (BrushSize.GetMin() <= UE_SMALL_NUMBER) return;
	if (Current.IsInsideOrOn(Wanted.Min) && Current.IsInsideOrOn(Wanted.Max)) return;

	// Placed volumes are static; this is a runtime change only, so let it move.
	Volume->GetRootComponent()->SetMobility(EComponentMobility::Movable);
	Volume->SetActorScale3D(Wanted.GetSize() / BrushSize);
	Volume->SetActorLocation(Volume->GetActorLocation() + (Wanted.GetCenter() - Current.GetCenter()));
	if (auto* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World))
	{
		NavSys->OnNavigationBoundsUpdated(Volume);
	}
	UE_LOG(LogTileVisualGrid, Log, TEXT("Navmesh bounds stretched from %s to the map, %s"), *Current.ToString(), *Volume->GetComponentsBoundingBox(true).ToString());
}

void ATileVisualGrid::FinalizeNavigation(const FBox& InDirtyArea)
{
	// The navigation system reads HISM instances through the cluster tree, which is normally built
	// asynchronously after AddInstances. Finish it now so the geometry is complete when the dirty
	// area is processed.
	for (const auto& [ChunkIndex, Chunk] : Chunks)
	{
		for (const auto& [Key, Component] : Chunk.Meshes)
		{
			if (Component) Component->BuildTreeIfOutdated(/*Async*/ false, /*ForceUpdate*/ false);
		}
		if (Chunk.Cliffs) Chunk.Cliffs->BuildTreeIfOutdated(/*Async*/ false, /*ForceUpdate*/ false);
		if (Chunk.WaterBlockers) Chunk.WaterBlockers->BuildTreeIfOutdated(/*Async*/ false, /*ForceUpdate*/ false);
		for (auto* Component : Chunk.Slopes)
		{
			if (Component) Component->BuildTreeIfOutdated(/*Async*/ false, /*ForceUpdate*/ false);
		}
	}

	auto* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!NavSys) return;

	// FitNavigationBounds reports changes to the volume. Streaming only changes local geometry.
	NavSys->AddDirtyArea(InDirtyArea, ENavigationDirtyFlag::All);
}

void ATileVisualGrid::HandleTilesChanged(TConstArrayView<FIntPoint> InTiles)
{
	// A tile's piece depends on its neighbours, and the smooth ground reads further (the blur, banks, mountain
	// normals), so a change can alter the chunks next door too.
	const auto Reach = UTerrainSettings::UseSmoothTerrain()
		? TileTerrain::GetChunkMargin(GetDefault<UTerrainSettings>()->Shape, WaterBankMaxDistance) : 1;
	// Corners and middles of the reach are enough while a step is no longer than a chunk.
	const auto Step = FMath::Clamp(Reach, 1, ChunkSize);
	TSet<FIntPoint> DirtyChunks;
	for (const FIntPoint& Tile : InTiles)
	{
		for (int32 DY = -Reach; DY <= Reach; DY += Step)
		{
			for (int32 DX = -Reach; DX <= Reach; DX += Step)
			{
				const auto Neighbor = Tile + FIntPoint(DX, DY);
				if (Neighbor.X < 0 || Neighbor.Y < 0) continue;
				DirtyChunks.Add(FIntPoint(Neighbor.X / ChunkSize, Neighbor.Y / ChunkSize));
			}
		}
	}

	// Only chunks that exist: tiles past the map edge produce chunk indices that were never built.
	TSet<FIntPoint> ExistingDirtyChunks;
	for (const auto& Chunk : DirtyChunks)
	{
		if (Chunks.Contains(Chunk))
		{
			ExistingDirtyChunks.Add(Chunk);
			continue;
		}
		if (auto* Mesh = MeshesInWork.Find(Chunk)) Mesh->bOutdated = true;
		if (bRegions) MarkFarPatches(Chunk);
	}

	RebuildChunks(ExistingDirtyChunks);
}

void ATileVisualGrid::SetOpenWater(TSet<FIntPoint> InTiles)
{
	TSet<FIntPoint> Changed;
	for (const auto& Tile : InTiles) if (!OpenWater.Contains(Tile)) Changed.Add(Tile / ChunkSize);
	for (const auto& Tile : OpenWater) if (!InTiles.Contains(Tile)) Changed.Add(Tile / ChunkSize);
	OpenWater = MoveTemp(InTiles);

	const auto* World = TileWorld.Get();
	if (!World || !World->HasTiles()) return;
	const auto& Grid = World->GetGrid();
	for (const auto& Chunk : Changed)
	{
		// A chunk drawn later reads the new set by itself.
		auto* Drawn = Chunks.Find(Chunk);
		if (!Drawn) continue;
		if (Drawn->WaterBlockers) Drawn->WaterBlockers->DestroyComponent();
		Drawn->WaterBlockers = nullptr;
		const auto [First, End] = GetChunkTiles(Grid, Chunk);
		BuildChunkWaterBlockers(Grid, Chunk, First, End);
		FinalizeNavigation(GetChunkBounds(Grid, Chunk));
	}
}

void ATileVisualGrid::HandleWorldCleared()
{
	OpenWater.Reset();
	ClearAllChunks();
}

void ATileVisualGrid::UnbindFromTileWorld()
{
	if (UTileWorldSubsystem* World = TileWorld.Get())
	{
		World->OnTilesChanged.RemoveAll(this);
		World->OnWorldCleared.RemoveAll(this);
	}
	TileWorld.Reset();
}

void ATileVisualGrid::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	NavMeshBoundsVolume = Cast<ANavMeshBoundsVolume>(UGameplayStatics::GetActorOfClass(this, ANavMeshBoundsVolume::StaticClass()));
}

void ATileVisualGrid::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (StreamingTicker.IsValid())
	{
		FTSTicker::RemoveTicker(StreamingTicker);
		StreamingTicker.Reset();
	}
	UnbindFromTileWorld();
	Super::EndPlay(EndPlayReason);
}
