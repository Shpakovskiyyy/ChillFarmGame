#include "TileWorldSubsystem.h"

#include "TilePuddles.h"

#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

DEFINE_LOG_CATEGORY_STATIC(LogCFGTileWorld, Log, All);


namespace TileWorldSubsystemPrivate
{
	FAutoConsoleCommandWithWorld PuddleReportCommand(
		TEXT("CFG.Puddles.Report"),
		TEXT("Logs how many tiles hold rain water, by type, and the nearest tile of each type holding at least its type's share (for BugItGo)."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* InWorld)
		{
			const UTileWorldSubsystem* Tiles = InWorld ? InWorld->GetSubsystem<UTileWorldSubsystem>() : nullptr;
			if (!Tiles || !Tiles->HasTiles()) return;

			const FTileGrid& Grid = Tiles->GetGrid();
			const FTileGridLayout& Layout = Grid.GetLayout();
			const APlayerController* Player = InWorld->GetFirstPlayerController();
			const FVector From = Player && Player->GetPawn() ? Player->GetPawn()->GetActorLocation() : Layout.TileCenter(Layout.Size / 2);

			TMap<ETileType, int32> PerType;
			TMap<ETileType, TPair<double, FIntPoint>> NearestDeep;
			for (int32 Y = 0; Y < Layout.Size.Y; ++Y)
			{
				for (int32 X = 0; X < Layout.Size.X; ++X)
				{
					const FIntPoint Tile(X, Y);
					const float Capacity = TilePuddles::GetCapacity(Grid, Tile);
					if (Capacity <= 0.f) continue;
					const ETileType Type = Grid.GetTile(Tile).Type;
					++PerType.FindOrAdd(Type);
					if (Capacity < TilePuddles::GetTypeCapacity(Type)) continue;
					const double Distance = FVector::DistSquared2D(From, Layout.TileCenter(Tile));
					const TPair<double, FIntPoint>* Nearest = NearestDeep.Find(Type);
					if (!Nearest || Distance < Nearest->Key) NearestDeep.Add(Type, { Distance, Tile });
				}
			}

			UE_LOG(LogCFGTileWorld, Display, TEXT("Tiles that hold rain water:"));
			for (const TPair<ETileType, int32>& Entry : PerType)
			{
				UE_LOG(LogCFGTileWorld, Display, TEXT("  %s: %d"), *UEnum::GetValueAsString(Entry.Key), Entry.Value);
			}
			for (const TPair<ETileType, TPair<double, FIntPoint>>& Entry : NearestDeep)
			{
				const FIntPoint Tile = Entry.Value.Value;
				const FVector Centre = Layout.TileCenter(Tile, Grid.GetTile(Tile).Height);
				UE_LOG(LogCFGTileWorld, Display, TEXT("  nearest deep: tile %d,%d (%s), capacity %.2f, BugItGo %.0f %.0f %.0f"),
					Tile.X, Tile.Y, *UEnum::GetValueAsString(Grid.GetTile(Tile).Type), TilePuddles::GetCapacity(Grid, Tile), Centre.X, Centre.Y, Centre.Z + 100.0);
			}
		}));
}


void UTileWorldSubsystem::Deinitialize()
{
	Grid = FTileGrid();
	Super::Deinitialize();
}

const FTileData* UTileWorldSubsystem::FindTileAt(const FVector& InWorldLocation, FIntPoint* OutCoordinates) const
{
	const FIntPoint Coordinates = Grid.GetLayout().WorldToTile(InWorldLocation);
	if (OutCoordinates) *OutCoordinates = Coordinates;
	return Grid.FindTile(Coordinates);
}

void UTileWorldSubsystem::ClearWorld()
{
	Grid = FTileGrid();
	++MapVersion;
	OnWorldCleared.Broadcast();
}

void UTileWorldSubsystem::SetGrid(FTileGrid&& InGrid)
{
	Grid = MoveTemp(InGrid);
	++MapVersion;
	OnWorldRebuilt.Broadcast();
}

ETileField UTileWorldSubsystem::MutateTile(const FIntPoint& InTile, const FTileMutation& InMutation, const FTileChangeContext& InContext)
{
	FTileChange Change;
	Change.ChangedFields = Grid.ApplyMutation(InTile, InMutation, &Change.Before);
	if (Change.ChangedFields == ETileField::None) return ETileField::None;

	Change.Coordinates = InTile;
	Change.After = Grid.GetTile(InTile);
	Change.Context = InContext;

	OnTileChanged.Broadcast(Change);

	const FIntPoint Changed[] = { InTile };
	OnTilesChanged.Broadcast(TConstArrayView<FIntPoint>(Changed));

	return Change.ChangedFields;
}

int32 UTileWorldSubsystem::MutateTiles(TConstArrayView<FIntPoint> InTiles, const FTileMutation& InMutation, const FTileChangeContext& InContext)
{
	TArray<FIntPoint> Changed;
	for (const FIntPoint& Tile : InTiles)
	{
		if (ApplyAndNotify(Tile, InMutation, InContext)) Changed.Add(Tile);
	}

	if (!Changed.IsEmpty()) OnTilesChanged.Broadcast(TConstArrayView<FIntPoint>(Changed));
	return Changed.Num();
}

int32 UTileWorldSubsystem::MutateTiles(TConstArrayView<TPair<FIntPoint, FTileMutation>> InEdits, const FTileChangeContext& InContext)
{
	TArray<FIntPoint> Changed;
	for (const TPair<FIntPoint, FTileMutation>& Edit : InEdits)
	{
		if (ApplyAndNotify(Edit.Key, Edit.Value, InContext)) Changed.Add(Edit.Key);
	}

	if (!Changed.IsEmpty()) OnTilesChanged.Broadcast(TConstArrayView<FIntPoint>(Changed));
	return Changed.Num();
}

bool UTileWorldSubsystem::ApplyAndNotify(const FIntPoint& InTile, const FTileMutation& InMutation, const FTileChangeContext& InContext)
{
	FTileChange Change;
	Change.ChangedFields = Grid.ApplyMutation(InTile, InMutation, &Change.Before);
	if (Change.ChangedFields == ETileField::None) return false;

	Change.Coordinates = InTile;
	Change.After = Grid.GetTile(InTile);
	Change.Context = InContext;
	OnTileChanged.Broadcast(Change);
	return true;
}

void UTileWorldSubsystem::NotifyExternalChange(const FTileChange& InChange) const
{
	OnTileChanged.Broadcast(InChange);
}
