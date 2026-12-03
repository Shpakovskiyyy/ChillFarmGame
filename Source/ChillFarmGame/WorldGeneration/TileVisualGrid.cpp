#include "TileVisualGrid.h"

#include "CFGCollision.h"
#include "TileGrid.h"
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
#include "ProceduralMeshComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogTileVisualGrid, Log, All);


ATileVisualGrid::ATileVisualGrid()
{
	PrimaryActorTick.bCanEverTick = false;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("RootComponent"));
	RootComponent->SetMobility(EComponentMobility::Static);
}

void ATileVisualGrid::RebuildAll(UTileWorldSubsystem& InTileWorld, int32 InChunkSize)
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

	const FTileGrid& Grid = InTileWorld.GetGrid();
	if (Grid.IsEmpty()) return;
	FitNavigationBounds(Grid);

	const double BuildStart = FPlatformTime::Seconds();
	if (bStreamChunks)
	{
		if (!StreamingTicker.IsValid())
		{
			StreamingTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &ATileVisualGrid::TickStreaming));
		}
		UpdateStreaming(/*bBuildAll*/ true);
		LogDrawnChunks(TEXT("around the focus"), FPlatformTime::Seconds() - BuildStart);
		return;
	}

	const FIntPoint Size = Grid.GetSize();
	for (int32 CY = 0; CY * ChunkSize < Size.Y; ++CY)
	{
		for (int32 CX = 0; CX * ChunkSize < Size.X; ++CX)
		{
			BuildChunk(Grid, FIntPoint(CX, CY));
		}
	}
	const double BuildSeconds = FPlatformTime::Seconds() - BuildStart;

	uint8 MaxLevel = 0;
	for (const FTileData& Tile : Grid.GetTiles()) MaxLevel = FMath::Max(MaxLevel, Tile.Height);
	FinalizeNavigation(Grid.GetLayout().GetWorldBounds(MaxLevel).ExpandBy(Grid.GetLayout().TileSize));
	LogDrawnChunks(TEXT("for the whole map"), BuildSeconds);
}

bool ATileVisualGrid::TickStreaming(float DeltaSeconds)
{
	const UTileWorldSubsystem* World = TileWorld.Get();
	if (bStreamChunks && World && World->HasTiles() && GetWorld() && !GetWorld()->bIsTearingDown)
	{
		UpdateStreaming(/*bBuildAll*/ false);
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
		if (!Terrain->GetBodyInstance() || !Terrain->GetBodyInstance()->IsValidBodyInstance()) return false;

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
			if (const FProcMeshSection* Data = Chunk.Terrain->GetProcMeshSection(Section)) TerrainTriangles += Data->ProcIndexBuffer.Num() / 3;
		}
	}
	UE_LOG(LogTileVisualGrid, Display, TEXT("Drew %d chunks %s: %d components, %d instances, %d terrain meshes with %d triangles, in %.3f s"),
		Chunks.Num(), InWhat, Components, Instances, TerrainMeshes, TerrainTriangles, InBuildSeconds);
}

FVector ATileVisualGrid::GetFocus() const
{
	UWorld* World = GetWorld();
	if (World && World->IsGameWorld())
	{
		if (const APlayerController* Player = World->GetFirstPlayerController())
		{
			if (const APawn* Pawn = Player->GetPawn()) return Pawn->GetActorLocation();
		}
		if (const AActor* Start = UGameplayStatics::GetActorOfClass(this, APlayerStart::StaticClass())) return Start->GetActorLocation();
	}
	if (bHasViewFocus) return ViewFocus;
	if (World && !World->ViewLocationsRenderedLastFrame.IsEmpty()) return World->ViewLocationsRenderedLastFrame[0];

	const UTileWorldSubsystem* Tiles = TileWorld.Get();
	return Tiles && Tiles->HasTiles() ? Tiles->GetGrid().GetLayout().GetWorldBounds(0).GetCenter() : FVector::ZeroVector;
}

double ATileVisualGrid::GetChunkDistance(const FTileGrid& InGrid, const FIntPoint& InChunk, const FVector& InPoint) const
{
	const FTileGridLayout& Layout = InGrid.GetLayout();
	const FIntPoint First(InChunk.X * ChunkSize, InChunk.Y * ChunkSize);
	const FIntPoint Last(FMath::Min(First.X + ChunkSize, Layout.Size.X) - 1, FMath::Min(First.Y + ChunkSize, Layout.Size.Y) - 1);
	const double HalfTile = Layout.TileSize * 0.5;
	const FVector Min = Layout.TileCenter(First, 0) - FVector(HalfTile, HalfTile, 0.0);
	const FVector Max = Layout.TileCenter(Last, 0) + FVector(HalfTile, HalfTile, 0.0);

	const double DX = FMath::Max3(Min.X - InPoint.X, 0.0, InPoint.X - Max.X);
	const double DY = FMath::Max3(Min.Y - InPoint.Y, 0.0, InPoint.Y - Max.Y);
	return FMath::Sqrt(DX * DX + DY * DY);
}

void ATileVisualGrid::UpdateStreaming(bool bBuildAll)
{
	const UTileWorldSubsystem* World = TileWorld.Get();
	if (!World || !World->HasTiles() || !TilesVisualSet) return;

	const FTileGrid& Grid = World->GetGrid();
	const FTileGridLayout& Layout = Grid.GetLayout();
	const FVector Focus = GetFocus();
	const FIntPoint NumChunks((Layout.Size.X + ChunkSize - 1) / ChunkSize, (Layout.Size.Y + ChunkSize - 1) / ChunkSize);

	// Drop chunks that fell far behind.
	TArray<FIntPoint> Loaded;
	Chunks.GetKeys(Loaded);
	int32 Dropped = 0;
	for (const FIntPoint& Chunk : Loaded)
	{
		if (GetChunkDistance(Grid, Chunk, Focus) <= StreamRadius * UnloadMargin) continue;
		const FBox Bounds = GetChunkBounds(Grid, Chunk);
		DestroyChunk(Chunk);
		FinalizeNavigation(Bounds);
		++Dropped;
	}
	if (Dropped > 0) UE_LOG(LogTileVisualGrid, Log, TEXT("Dropped %d chunks far from (%.0f, %.0f)"), Dropped, Focus.X, Focus.Y);

	// Missing chunks in range, nearest first.
	const int32 Reach = FMath::CeilToInt32(StreamRadius / (Layout.TileSize * ChunkSize)) + 1;
	const FIntPoint FocusChunk(
		FMath::Clamp(FMath::FloorToInt32((Focus.X - Layout.Origin.X) / (Layout.TileSize * ChunkSize)), 0, NumChunks.X - 1),
		FMath::Clamp(FMath::FloorToInt32((Focus.Y - Layout.Origin.Y) / (Layout.TileSize * ChunkSize)), 0, NumChunks.Y - 1));
	TArray<TPair<double, FIntPoint>> Missing;
	for (int32 CY = FMath::Max(0, FocusChunk.Y - Reach); CY <= FMath::Min(NumChunks.Y - 1, FocusChunk.Y + Reach); ++CY)
	{
		for (int32 CX = FMath::Max(0, FocusChunk.X - Reach); CX <= FMath::Min(NumChunks.X - 1, FocusChunk.X + Reach); ++CX)
		{
			const FIntPoint Chunk(CX, CY);
			if (Chunks.Contains(Chunk)) continue;
			const double Distance = GetChunkDistance(Grid, Chunk, Focus);
			if (Distance <= StreamRadius) Missing.Emplace(Distance, Chunk);
		}
	}
	if (Missing.IsEmpty()) return;
	UE_LOG(LogTileVisualGrid, Verbose, TEXT("%d chunks missing around (%.0f, %.0f)"), Missing.Num(), Focus.X, Focus.Y);
	Missing.Sort([](const TPair<double, FIntPoint>& A, const TPair<double, FIntPoint>& B) { return A.Key < B.Key; });

	// The ground under the focus and right around it is built now, whatever the budget.
	const double MustBuildDistance = Layout.TileSize * ChunkSize * 0.5;
	const double Start = FPlatformTime::Seconds();
	FBox DirtyArea(ForceInit);
	int32 Built = 0;
	for (const TPair<double, FIntPoint>& Entry : Missing)
	{
		const bool bMustBuild = bBuildAll || Entry.Key <= MustBuildDistance || Built == 0;
		const bool bInBudget = (FPlatformTime::Seconds() - Start) * 1000.0 < BuildBudgetMs;
		if (!bMustBuild && !bInBudget) break;

		// Chunks streamed in at the edge of the range get their collision a few frames late; nothing is
		// near enough to stand on them yet, and cooking it here would cost most of the build.
		BuildChunk(Grid, Entry.Value, /*bInCollisionLater*/ !bBuildAll && Entry.Key > MustBuildDistance);
		DirtyArea += GetChunkBounds(Grid, Entry.Value);
		++Built;
	}
	if (DirtyArea.IsValid) FinalizeNavigation(DirtyArea);
	UE_LOG(LogTileVisualGrid, Log, TEXT("Built %d chunks around (%.0f, %.0f) in %.1f ms, %d drawn"),
		Built, Focus.X, Focus.Y, (FPlatformTime::Seconds() - Start) * 1000.0, Chunks.Num());
}

void ATileVisualGrid::RebuildChunks(const TSet<FIntPoint>& InChunks)
{
	const UTileWorldSubsystem* World = TileWorld.Get();
	if (!World || !World->HasTiles()) return;

	const FTileGrid& Grid = World->GetGrid();

	FBox DirtyArea(ForceInit);
	for (const FIntPoint& Chunk : InChunks)
	{
		DestroyChunk(Chunk);
		BuildChunk(Grid, Chunk);
		DirtyArea += GetChunkBounds(Grid, Chunk);
	}

	if (DirtyArea.IsValid) FinalizeNavigation(DirtyArea);
}

void ATileVisualGrid::ClearAllChunks()
{
	TArray<FIntPoint> ChunkKeys;
	Chunks.GetKeys(ChunkKeys);
	for (const FIntPoint& Chunk : ChunkKeys) DestroyChunk(Chunk);
	Chunks.Empty();

	// Older versions kept chunk components in a saved property, so a level saved back then can still
	// contain some. This actor owns no other instanced meshes, so anything left over is stale.
	TArray<UHierarchicalInstancedStaticMeshComponent*> Leftovers;
	GetComponents(Leftovers);
	for (UHierarchicalInstancedStaticMeshComponent* Component : Leftovers)
	{
		if (Component) Component->DestroyComponent();
	}
}

void ATileVisualGrid::BuildChunk(const FTileGrid& InGrid, const FIntPoint& InChunk, bool bInCollisionLater)
{
	if (!TilesVisualSet)
	{
		UE_LOG(LogTileVisualGrid, Error, TEXT("'%s' Cannot draw tiles: TilesVisualSet is not assigned"), *GetNameSafe(this));
		return;
	}

	const FTileGridLayout& Layout = InGrid.GetLayout();
	const FIntPoint First(InChunk.X * ChunkSize, InChunk.Y * ChunkSize);
	const FIntPoint End(FMath::Min(First.X + ChunkSize, Layout.Size.X), FMath::Min(First.Y + ChunkSize, Layout.Size.Y));

	// The smooth terrain draws the ground and the water; only the water blockers are still pieces.
	const bool bSmoothTerrain = UTerrainSettings::UseSmoothTerrain();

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
	const ETileSlopeShape PieceShapes[NumPieceShapes] = { ETileSlopeShape::Edge, ETileSlopeShape::OuterCorner, ETileSlopeShape::InnerCorner };
	TMap<FTileVisualKey, TArray<FPlacedTile>> SlopePiecesByKey[NumPieceShapes];

	for (int32 Y = First.Y; Y < End.Y; ++Y)
	{
		for (int32 X = First.X; X < End.X; ++X)
		{
			const FIntPoint Tile(X, Y);
			const FTileData& Data = InGrid.GetTile(Tile);
			if (!Data.IsGenerated()) continue;
			if (bSmoothTerrain) continue;

			// A slope is drawn with the plain centre piece's material: edge pieces would not line up with it.
			FTileVisualKey Key = Data.IsSlope()
				? FTileNeighborResolver::Resolve(Data.Type, 0xFF)
				: FTileNeighborResolver::Resolve(Data.Type, FTileNeighborResolver::ComputeSameTypeMask(InGrid, Tile));
			Key.bWatered = Data.HasFlag(ETileFlags::Watered);

			TMap<FTileVisualKey, TArray<FPlacedTile>>* Group = &TilesByKey;
			if (Data.IsSlope())
			{
				FIntPoint MeshFacing;
				const ETileSlopeShape Shape = TileData::GetSlopeShape(Data.Slope);
				for (int32 PieceIndex = 0; PieceIndex < NumPieceShapes; ++PieceIndex)
				{
					if (PieceShapes[PieceIndex] == Shape && TilesVisualSet->GetSlopeMesh(Shape, MeshFacing)) Group = &SlopePiecesByKey[PieceIndex];
				}

				// An inner corner without its own piece: two edge pieces rising to its two raised edges.
				// Together they are solid and close the corner's sides, so no gap opens under it.
				if (Group == &TilesByKey && Shape == ETileSlopeShape::InnerCorner && TilesVisualSet->GetSlopeMesh(ETileSlopeShape::Edge, MeshFacing))
				{
					const FIntPoint LowCorner = TileData::GetSlopeFacing(Data.Slope);
					TArray<FPlacedTile>& Edges = SlopePiecesByKey[0].FindOrAdd(Key);
					Edges.Add({ Tile, Key.Rotation, TileData::MakeEdgeSlope(FIntPoint(-LowCorner.X, 0)) });
					Edges.Add({ Tile, Key.Rotation, TileData::MakeEdgeSlope(FIntPoint(0, -LowCorner.Y)) });
					continue;
				}
			}
			Group->FindOrAdd(Key).Add({ Tile, Key.Rotation, Data.Slope });
		}
	}

	FTileChunkVisualData& Chunk = Chunks.FindOrAdd(InChunk);
	Chunk.ChunkCoordinate = InChunk;

	// Computed on the first water component, so chunks without water pay nothing.
	TOptional<FTileWaterBankField> WaterBanks;

	for (const auto& [Key, Tiles] : TilesByKey)
	{
		const UTileTypeVisualData* const* TypeVisualsPtr = TilesVisualSet->TileTypeVisuals.Find(Key.TileType);
		const UTileTypeVisualData* TypeVisuals = TypeVisualsPtr ? *TypeVisualsPtr : nullptr;
		const FTileTypeVisualVariant* Variant = TypeVisuals ? TypeVisuals->FindVisualVariantOrFallback(Key) : nullptr;
		UStaticMesh* VariantMesh = Variant ? Variant->GetMesh() : nullptr;
		if (!VariantMesh)
		{
			UE_LOG(LogTileVisualGrid, Warning, TEXT("'%s' Has no mesh for tile type %s, %d tiles are not drawn"),
				*GetNameSafe(TilesVisualSet), *UEnum::GetValueAsString(Key.TileType), Tiles.Num());
			continue;
		}

		// Place the mesh so the centre of its bounds sits on the tile centre and its top is flush with
		// the tile's level. Works whatever the mesh pivot is (centred plane, corner pivot, cube).
		const FBox MeshBounds = VariantMesh->GetBoundingBox();
		const FVector MeshAnchor(MeshBounds.GetCenter().X, MeshBounds.GetCenter().Y, MeshBounds.Max.Z);

		TArray<FTransform> Transforms;
		Transforms.Reserve(Tiles.Num());
		for (const FPlacedTile& Placed : Tiles)
		{
			const uint8 Level = InGrid.GetTile(Placed.Tile).Height;

			// A slope without a piece: tilt the tile for an edge, otherwise draw it flat, an inner
			// corner (mostly high) on the level above.
			const ETileSlopeShape Shape = TileData::GetSlopeShape(Placed.Slope);
			if (Shape == ETileSlopeShape::Edge)
			{
				Transforms.Add(TileCliffs::MakeTiltedTileTransform(Layout, Placed.Tile, Level, TileData::GetSlopeFacing(Placed.Slope), MeshBounds));
				continue;
			}

			const FQuat Rotation(FRotator(0.f, static_cast<float>(Placed.Rotation), 0.f));
			const FVector TileCenter = Layout.TileCenter(Placed.Tile, Shape == ETileSlopeShape::InnerCorner ? Level + 1 : Level);
			Transforms.Emplace(Rotation, TileCenter - Rotation.RotateVector(MeshAnchor));
		}

		const FString BaseName = FString::Printf(TEXT("Chunk_X%d_Y%d_%s_%s%s"),
			InChunk.X, InChunk.Y,
			*UEnum::GetValueAsString(Key.TileType),
			*UEnum::GetValueAsString(Key.VisualPositionType),
			Key.bWatered ? TEXT("_Watered") : TEXT(""));

		UHierarchicalInstancedStaticMeshComponent* Component = CreateChunkComponent(BaseName, VariantMesh, Variant->GetMaterial(Key.bWatered));
		if (Key.TileType == ETileType::Water)
		{
			// Water is a type of its own, so its components are its own and other tiles carry no extra data.
			if (!WaterBanks.IsSet()) WaterBanks = FTileWaterBankField::Compute(InGrid, First, End, WaterBankMaxDistance);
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
		UStaticMesh* PieceMesh = TilesVisualSet->GetSlopeMesh(PieceShapes[PieceIndex], MeshFacing);
		if (!PieceMesh) continue;
		const FBox MeshBounds = PieceMesh->GetBoundingBox();

		for (const auto& [Key, Tiles] : SlopePiecesByKey[PieceIndex])
		{
			const UTileTypeVisualData* const* TypeVisualsPtr = TilesVisualSet->TileTypeVisuals.Find(Key.TileType);
			const FTileTypeVisualVariant* Variant = TypeVisualsPtr && *TypeVisualsPtr ? (*TypeVisualsPtr)->FindVisualVariantOrFallback(Key) : nullptr;

			TArray<FTransform> Transforms;
			Transforms.Reserve(Tiles.Num());
			for (const FPlacedTile& Placed : Tiles)
			{
				Transforms.Add(TileCliffs::MakeSlopePieceTransform(Layout, Placed.Tile, InGrid.GetTile(Placed.Tile).Height,
					TileData::GetSlopeFacing(Placed.Slope), MeshBounds, MeshFacing));
			}

			const FString BaseName = FString::Printf(TEXT("Chunk_X%d_Y%d_%s_%s%s"),
				InChunk.X, InChunk.Y, *UEnum::GetValueAsString(Key.TileType), PieceNames[PieceIndex], Key.bWatered ? TEXT("_Watered") : TEXT(""));
			UHierarchicalInstancedStaticMeshComponent* Component = CreateChunkComponent(BaseName, PieceMesh, Variant ? Variant->GetMaterial(Key.bWatered) : nullptr);
			Component->AddInstances(Transforms, /*bShouldReturnIndices*/ false, /*bWorldSpace*/ true);

			Chunk.Slopes.Add(Component);
		}
	}

	if (bSmoothTerrain) BuildChunkTerrain(InGrid, InChunk, First, End, bInCollisionLater);
	else BuildChunkCliffs(InGrid, InChunk, First, End);
	BuildChunkWaterBlockers(InGrid, InChunk, First, End);
}

FTileTerrainPalette ATileVisualGrid::MakeTerrainPalette() const
{
	const FName Parameter = GetDefault<UTerrainSettings>()->ColorParameter;
	const auto ReadColor = [Parameter](const UMaterialInterface* InMaterial, FLinearColor& OutColor)
	{
		FLinearColor Color;
		if (!InMaterial || !InMaterial->GetVectorParameterValue(FHashedMaterialParameterInfo(Parameter), Color)) return false;
		OutColor = Color;
		return true;
	};

	FTileTerrainPalette Palette;
	for (const ETileType Type : TEnumRange<ETileType>())
	{
		const int32 Index = static_cast<int32>(Type);
		const UTileTypeVisualData* const* VisualsPtr = TilesVisualSet->TileTypeVisuals.Find(Type);
		FTileVisualKey Key;
		Key.TileType = Type;
		const FTileTypeVisualVariant* Variant = VisualsPtr && *VisualsPtr ? (*VisualsPtr)->FindVisualVariantOrFallback(Key) : nullptr;
		if (!Variant || !ReadColor(Variant->GetMaterial(false), Palette.Types[Index]))
		{
			UE_LOG(LogTileVisualGrid, Warning, TEXT("'%s' No '%s' colour for tile type %s, the terrain paints it grey"),
				*GetNameSafe(TilesVisualSet), *Parameter.ToString(), *UEnum::GetValueAsString(Type));
		}
		if (!Variant || !ReadColor(Variant->GetMaterial(true), Palette.WateredTypes[Index])) Palette.WateredTypes[Index] = Palette.Types[Index];
	}
	ReadColor(TilesVisualSet->GetCliffMaterial(), Palette.Cliff);

	// Only the shore's slope under the water shows: wet, darker sand.
	Palette.WaterBed = Palette.Types[static_cast<int32>(ETileType::Sand)] * 0.7f;
	Palette.WaterBed.A = 1.f;
	return Palette;
}

void ATileVisualGrid::BuildChunkTerrain(const FTileGrid& InGrid, const FIntPoint& InChunk, const FIntPoint& InFirst, const FIntPoint& InEnd, bool bInCollisionLater)
{
	const UTerrainSettings* Settings = GetDefault<UTerrainSettings>();
	UMaterialInterface* Material = Settings->TerrainMaterial.LoadSynchronous();
	if (!Material)
	{
		UE_LOG(LogTileVisualGrid, Warning, TEXT("No terrain material (Project Settings > Game > Terrain), chunk (%d, %d) uses the default material"), InChunk.X, InChunk.Y);
	}

	UMaterialInterface* WaterMaterial = Settings->WaterMaterial.LoadSynchronous();

	const double MeshStart = FPlatformTime::Seconds();
	FTileTerrainMesh Ground, Water;
	TileTerrain::BuildChunk(InGrid, Settings->Shape, MakeTerrainPalette(), InFirst, InEnd, Ground, Water, WaterBankMaxDistance);
	if (Ground.Triangles.IsEmpty()) return;
	const double MeshSeconds = FPlatformTime::Seconds() - MeshStart;
	const double ComponentStart = FPlatformTime::Seconds();

	const FName UniqueName = MakeUniqueObjectName(this, UProceduralMeshComponent::StaticClass(), *FString::Printf(TEXT("Chunk_X%d_Y%d_Terrain"), InChunk.X, InChunk.Y));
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

	// Section 0 the ground, which collides; section 1 the water, which does not (the water blockers
	// keep characters out, and clicks go through it to the tile below). Every new section cooks the
	// collision again, so the water goes in first, while there is nothing to cook yet.
	const TArray<FVector2D> NoUVs;
	if (!Water.Triangles.IsEmpty())
	{
		Component->CreateMeshSection_LinearColor(1, Water.Positions, Water.Triangles, Water.Normals, Water.UV0, Water.UV1, NoUVs, NoUVs,
			Water.Colors, TArray<FProcMeshTangent>(), /*bCreateCollision*/ false, /*bSRGBConversion*/ false);
		if (WaterMaterial) Component->SetMaterial(1, WaterMaterial);
	}
	Component->CreateMeshSection_LinearColor(0, Ground.Positions, Ground.Triangles, Ground.Normals, Ground.UV0, Ground.UV1, NoUVs, NoUVs,
		Ground.Colors, TArray<FProcMeshTangent>(), /*bCreateCollision*/ true, /*bSRGBConversion*/ false);
	if (Material) Component->SetMaterial(0, Material);
	Component->RegisterComponent();
	UE_LOG(LogTileVisualGrid, Verbose, TEXT("Terrain of chunk (%d, %d): mesh %.1f ms, component and collision %.1f ms, %d + %d triangles"),
		InChunk.X, InChunk.Y, MeshSeconds * 1000.0, (FPlatformTime::Seconds() - ComponentStart) * 1000.0, Ground.NumTriangles(), Water.NumTriangles());

	Chunks.FindOrAdd(InChunk).Terrain = Component;
	if (bInCollisionLater) TerrainAwaitingCollision.Add(Component);
}

void ATileVisualGrid::BuildChunkWaterBlockers(const FTileGrid& InGrid, const FIntPoint& InChunk, const FIntPoint& InFirst, const FIntPoint& InEnd)
{
	// Tall enough that a character on a bank can neither step nor jump in.
	constexpr int32 BlockerLevels = 3;

	const FTileGridLayout& Layout = InGrid.GetLayout();
	TArray<FIntPoint> WaterTiles;
	for (int32 Y = InFirst.Y; Y < InEnd.Y; ++Y)
	{
		for (int32 X = InFirst.X; X < InEnd.X; ++X)
		{
			if (InGrid.GetTile(FIntPoint(X, Y)).IsWater()) WaterTiles.Add(FIntPoint(X, Y));
		}
	}
	if (WaterTiles.IsEmpty()) return;

	// Any box works; the cliff mesh is one the visual set already has.
	UStaticMesh* Mesh = TilesVisualSet->GetCliffMesh();
	if (!Mesh)
	{
		UE_LOG(LogTileVisualGrid, Warning, TEXT("'%s' Has no cliff mesh, water in chunk (%d, %d) can be walked on"),
			*GetNameSafe(TilesVisualSet), InChunk.X, InChunk.Y);
		return;
	}

	const FBox MeshBounds = Mesh->GetBoundingBox();
	TArray<FTransform> Transforms;
	Transforms.Reserve(WaterTiles.Num());
	for (const FIntPoint& Tile : WaterTiles)
	{
		const int32 Level = InGrid.GetTile(Tile).Height;
		Transforms.Add(TileCliffs::MakeColumnTransform(Layout, Tile, Level, Level + BlockerLevels, MeshBounds));
	}

	UHierarchicalInstancedStaticMeshComponent* Component = CreateChunkComponent(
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
}

void ATileVisualGrid::BuildChunkCliffs(const FTileGrid& InGrid, const FIntPoint& InChunk, const FIntPoint& InFirst, const FIntPoint& InEnd)
{
	TArray<FTileCliffFace> Faces;
	TileCliffs::CollectFaces(InGrid, InFirst, InEnd, Faces);
	if (Faces.IsEmpty()) return;

	UStaticMesh* Mesh = TilesVisualSet->GetCliffMesh();
	if (!Mesh)
	{
		UE_LOG(LogTileVisualGrid, Warning, TEXT("'%s' Has no cliff mesh, %d cliff sides in chunk (%d, %d) are not drawn"),
			*GetNameSafe(TilesVisualSet), Faces.Num(), InChunk.X, InChunk.Y);
		return;
	}

	const FTileGridLayout& Layout = InGrid.GetLayout();
	const FBox MeshBounds = Mesh->GetBoundingBox();
	const double Thickness = Layout.TileSize * TilesVisualSet->CliffThickness;

	TArray<FTransform> Transforms;
	Transforms.Reserve(Faces.Num());
	for (const FTileCliffFace& Face : Faces)
	{
		Transforms.Add(TileCliffs::MakeWallTransform(Layout, Face, MeshBounds, Thickness));
	}

	UHierarchicalInstancedStaticMeshComponent* Component = CreateChunkComponent(
		FString::Printf(TEXT("Chunk_X%d_Y%d_Cliffs"), InChunk.X, InChunk.Y), Mesh, TilesVisualSet->GetCliffMaterial());
	Component->AddInstances(Transforms, /*bShouldReturnIndices*/ false, /*bWorldSpace*/ true);

	Chunks.FindOrAdd(InChunk).Cliffs = Component;
}

UHierarchicalInstancedStaticMeshComponent* ATileVisualGrid::CreateChunkComponent(const FString& InBaseName, UStaticMesh* InMesh, UMaterialInterface* InMaterial)
{
	// A destroyed component keeps its name until garbage collection, so ask for a unique one.
	const FName UniqueName = MakeUniqueObjectName(this, UHierarchicalInstancedStaticMeshComponent::StaticClass(), FName(*InBaseName));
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
	FTileChunkVisualData* Chunk = Chunks.Find(InChunk);
	if (!Chunk) return;

	for (const auto& [Key, Component] : Chunk->Meshes)
	{
		if (Component) Component->DestroyComponent();
	}
	if (Chunk->Cliffs) Chunk->Cliffs->DestroyComponent();
	if (Chunk->WaterBlockers) Chunk->WaterBlockers->DestroyComponent();
	for (UHierarchicalInstancedStaticMeshComponent* Component : Chunk->Slopes)
	{
		if (Component) Component->DestroyComponent();
	}
	if (Chunk->Terrain) Chunk->Terrain->DestroyComponent();
	Chunks.Remove(InChunk);
}

FBox ATileVisualGrid::GetChunkBounds(const FTileGrid& InGrid, const FIntPoint& InChunk) const
{
	const FTileGridLayout& Layout = InGrid.GetLayout();
	const FIntPoint First(InChunk.X * ChunkSize, InChunk.Y * ChunkSize);
	const FIntPoint Last(FMath::Min(First.X + ChunkSize, Layout.Size.X) - 1, FMath::Min(First.Y + ChunkSize, Layout.Size.Y) - 1);

	uint8 MaxLevel = 0;
	for (int32 Y = First.Y; Y <= Last.Y; ++Y)
	{
		for (int32 X = First.X; X <= Last.X; ++X)
		{
			MaxLevel = FMath::Max(MaxLevel, InGrid.GetTile(FIntPoint(X, Y)).Height);
		}
	}

	const double HalfTile = Layout.TileSize * 0.5;
	FBox Bounds(ForceInit);
	Bounds += Layout.TileCenter(First, 0) - FVector(HalfTile, HalfTile, Layout.LevelHeight);
	Bounds += Layout.TileCenter(Last, MaxLevel) + FVector(HalfTile, HalfTile, Layout.LevelHeight);
	return Bounds;
}

void ATileVisualGrid::FitNavigationBounds(const FTileGrid& InGrid)
{
	ANavMeshBoundsVolume* Volume = NavMeshBoundsVolume.Get();
	UWorld* World = GetWorld();
	if (!Volume || !World || !World->IsGameWorld() || !Volume->GetRootComponent()) return;

	uint8 MaxLevel = 0;
	for (const FTileData& Tile : InGrid.GetTiles()) MaxLevel = FMath::Max(MaxLevel, Tile.Height);
	const FTileGridLayout& Layout = InGrid.GetLayout();
	FBox Wanted = Layout.GetWorldBounds(MaxLevel + 2);
	Wanted.Min.Z = Layout.Origin.Z - 2.0 * Layout.LevelHeight;

	// The volume's brush, unscaled, from its bounds now: the scale that makes it the wanted size.
	const FBox Current = Volume->GetComponentsBoundingBox(/*bNonColliding*/ true);
	const FVector Scale = Volume->GetActorScale3D();
	if (!Current.IsValid || Scale.GetMin() <= UE_SMALL_NUMBER) return;
	const FVector BrushSize = Current.GetSize() / Scale;
	if (BrushSize.GetMin() <= UE_SMALL_NUMBER) return;
	if (Current.IsInsideOrOn(Wanted.Min) && Current.IsInsideOrOn(Wanted.Max)) return;

	// Placed volumes are static; this is a runtime change only, so let it move.
	Volume->GetRootComponent()->SetMobility(EComponentMobility::Movable);
	Volume->SetActorScale3D(Wanted.GetSize() / BrushSize);
	Volume->SetActorLocation(Volume->GetActorLocation() + (Wanted.GetCenter() - Current.GetCenter()));
	if (auto* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World)) NavSys->OnNavigationBoundsUpdated(Volume);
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
		for (UHierarchicalInstancedStaticMeshComponent* Component : Chunk.Slopes)
		{
			if (Component) Component->BuildTreeIfOutdated(/*Async*/ false, /*ForceUpdate*/ false);
		}
	}

	if (auto* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
	{
		NavSys->AddDirtyArea(InDirtyArea, ENavigationDirtyFlag::All);
		if (NavMeshBoundsVolume.IsValid()) NavSys->OnNavigationBoundsUpdated(NavMeshBoundsVolume.Get());
	}
}

void ATileVisualGrid::HandleTilesChanged(TConstArrayView<FIntPoint> InTiles)
{
	// A tile's piece depends on its neighbours, so a change can alter the chunk next door too.
	TSet<FIntPoint> DirtyChunks;
	for (const FIntPoint& Tile : InTiles)
	{
		for (int32 DY = -1; DY <= 1; ++DY)
		{
			for (int32 DX = -1; DX <= 1; ++DX)
			{
				const FIntPoint Neighbor = Tile + FIntPoint(DX, DY);
				if (Neighbor.X < 0 || Neighbor.Y < 0) continue;
				DirtyChunks.Add(FIntPoint(Neighbor.X / ChunkSize, Neighbor.Y / ChunkSize));
			}
		}
	}

	// Only chunks that exist: tiles past the map edge produce chunk indices that were never built.
	TSet<FIntPoint> ExistingDirtyChunks;
	for (const FIntPoint& Chunk : DirtyChunks)
	{
		if (Chunks.Contains(Chunk)) ExistingDirtyChunks.Add(Chunk);
	}

	RebuildChunks(ExistingDirtyChunks);
}

void ATileVisualGrid::HandleWorldCleared()
{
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
