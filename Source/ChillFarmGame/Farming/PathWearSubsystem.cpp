#include "PathWearSubsystem.h"

#include "FarmSaveGame.h"
#include "PathWearVisuals.h"
#include "TileMutation.h"
#include "TileWorldSubsystem.h"

#include "Engine/World.h"


namespace PathWearSubsystemPrivate
{
	bool IsFreeGrass(const FTileData& InTile)
	{
		return InTile.Type == ETileType::Grass && !InTile.HasFlag(ETileFlags::Occupied);
	}
}


bool UPathWearSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UPathWearSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (auto* Tiles = Collection.InitializeDependency<UTileWorldSubsystem>()) Bind(*Tiles);
}

void UPathWearSubsystem::Deinitialize()
{
	UnbindFromTileWorld();
	Wear.Reset();
	Super::Deinitialize();
}

void UPathWearSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Visuals = InWorld.SpawnActor<APathWearVisuals>(Params);
	if (Visuals) Visuals->Bind(*this);
}

void UPathWearSubsystem::Bind(UTileWorldSubsystem& InTileWorld)
{
	UnbindFromTileWorld();
	TileWorld = &InTileWorld;
	InTileWorld.OnTileChanged.AddUObject(this, &UPathWearSubsystem::HandleTileChanged);
	InTileWorld.OnWorldCleared.AddUObject(this, &UPathWearSubsystem::HandleWorldReset);
	InTileWorld.OnWorldRebuilt.AddUObject(this, &UPathWearSubsystem::HandleWorldReset);
}

void UPathWearSubsystem::UnbindFromTileWorld()
{
	if (auto* Tiles = TileWorld.Get())
	{
		Tiles->OnTileChanged.RemoveAll(this);
		Tiles->OnWorldCleared.RemoveAll(this);
		Tiles->OnWorldRebuilt.RemoveAll(this);
	}
	TileWorld.Reset();
}

void UPathWearSubsystem::Step(const FIntPoint& InTile)
{
	if (CanWear(InTile) && Wear.Step(InTile)) OnPathsChanged.Broadcast();
}

void UPathWearSubsystem::PassNight()
{
	if (Wear.PassNight()) OnPathsChanged.Broadcast();
}

void UPathWearSubsystem::CaptureTo(TArray<FSavedPathWear>& OutSaved) const
{
	OutSaved.Reset();
	for (const auto& Pair : Wear.GetAll())
	{
		auto& Saved = OutSaved.AddDefaulted_GetRef();
		Saved.Coordinates = Pair.Key;
		Saved.Wear = Pair.Value;
	}
}

void UPathWearSubsystem::Restore(TConstArrayView<FSavedPathWear> InSaved)
{
	Wear.Reset();
	for (const auto& Saved : InSaved) if (CanWear(Saved.Coordinates)) Wear.Set(Saved.Coordinates, Saved.Wear);
	OnPathsChanged.Broadcast();
}

bool UPathWearSubsystem::CanWear(const FIntPoint& InTile) const
{
	const auto* Tiles = TileWorld.Get();
	const auto* Tile = Tiles ? Tiles->GetGrid().FindTile(InTile) : nullptr;
	return Tile && PathWearSubsystemPrivate::IsFreeGrass(*Tile);
}

void UPathWearSubsystem::HandleTileChanged(const FTileChange& InChange)
{
	if (!PathWearSubsystemPrivate::IsFreeGrass(InChange.After) && Wear.Clear(InChange.Coordinates)) OnPathsChanged.Broadcast();
}

void UPathWearSubsystem::HandleWorldReset()
{
	Wear.Reset();
	OnPathsChanged.Broadcast();
}
