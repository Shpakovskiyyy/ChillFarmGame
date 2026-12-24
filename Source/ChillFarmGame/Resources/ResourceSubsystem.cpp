#include "ResourceSubsystem.h"

#include "ResourceRules.h"
#include "TileMutation.h"
#include "TileWorldSubsystem.h"

#include "Engine/World.h"


void UResourceSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (auto* Tiles = Collection.InitializeDependency<UTileWorldSubsystem>()) BindToTileWorld(*Tiles);
}

void UResourceSubsystem::Deinitialize()
{
	UnbindFromTileWorld();
	Resources.Reset();
	Generated.Reset();
	Super::Deinitialize();
}

void UResourceSubsystem::BindToTileWorld(UTileWorldSubsystem& InTileWorld)
{
	if (TileWorld.Get() == &InTileWorld) return;
	UnbindFromTileWorld();

	TileWorld = &InTileWorld;
	InTileWorld.OnTileChanged.AddUObject(this, &UResourceSubsystem::HandleTileChanged);
	InTileWorld.OnWorldCleared.AddUObject(this, &UResourceSubsystem::HandleWorldReset);
	InTileWorld.OnWorldRebuilt.AddUObject(this, &UResourceSubsystem::HandleWorldReset);
}

void UResourceSubsystem::UnbindFromTileWorld()
{
	if (auto* Tiles = TileWorld.Get())
	{
		Tiles->OnTileChanged.RemoveAll(this);
		Tiles->OnWorldCleared.RemoveAll(this);
		Tiles->OnWorldRebuilt.RemoveAll(this);
	}
	TileWorld.Reset();
}

void UResourceSubsystem::SetGeneratedResources(TConstArrayView<FTileResource> InResources)
{
	Resources.Reset();
	Resources.Reserve(InResources.Num());
	for (const auto& Resource : InResources) if (Resource.Type) Resources.Add(Resource.Tile, Resource);
	Generated = Resources;

	OnResourcesReset.Broadcast();
}

bool UResourceSubsystem::RemoveResource(const FIntPoint& InTile, const FTileChangeContext& InContext)
{
	if (!Resources.Remove(InTile)) return false;

	if (auto* Tiles = TileWorld.Get())
	{
		TGuardValue<bool> Guard(bChangingTiles, true);
		Tiles->MutateTile(InTile, FTileMutation().SetFlag(ETileFlags::Occupied, false), InContext);
	}

	const FIntPoint Changed[] = { InTile };
	OnResourcesChanged.Broadcast(TConstArrayView<FIntPoint>(Changed));
	return true;
}

void UResourceSubsystem::SetKeepClear(TSet<FIntPoint> InTiles)
{
	KeepClear = MoveTemp(InTiles);
}

bool UResourceSubsystem::CanAddResource(const FTileResource& InResource) const
{
	const auto* Tiles = TileWorld.Get();
	if (!Tiles || !InResource.Type || Resources.Contains(InResource.Tile)) return false;
	if (KeepClear.Contains(InResource.Tile)) return false;

	const auto* Tile = Tiles->GetGrid().FindTile(InResource.Tile);
	return Tile && ResourceRules::CanStandOn(*Tile) && !Tile->HasFlag(ETileFlags::Occupied);
}

bool UResourceSubsystem::AddResource(const FTileResource& InResource, const FTileChangeContext& InContext)
{
	if (!CanAddResource(InResource)) return false;

	Resources.Add(InResource.Tile, InResource);
	{
		TGuardValue<bool> Guard(bChangingTiles, true);
		TileWorld->MutateTile(InResource.Tile, FTileMutation().SetFlag(ETileFlags::Occupied, true), InContext);
	}

	const FIntPoint Changed[] = { InResource.Tile };
	OnResourcesChanged.Broadcast(TConstArrayView<FIntPoint>(Changed));
	return true;
}

bool UResourceSubsystem::RestoreGenerated(const FIntPoint& InTile)
{
	const auto* Tiles = TileWorld.Get();
	const auto* Tile = Tiles ? Tiles->GetGrid().FindTile(InTile) : nullptr;
	const auto* Resource = Generated.Find(InTile);
	if (!Resource || !Tile || Resources.Contains(InTile) || KeepClear.Contains(InTile)) return false;
	if (!Tile->HasFlag(ETileFlags::Occupied) || !ResourceRules::CanStandOn(*Tile)) return false;

	Resources.Add(InTile, *Resource);
	const FIntPoint Changed[] = { InTile };
	OnResourcesChanged.Broadcast(TConstArrayView<FIntPoint>(Changed));
	return true;
}

bool UResourceSubsystem::Regrow(const FIntPoint& InTile, float InGrowth, const FTileChangeContext& InContext)
{
	const auto* Placed = Generated.Find(InTile);
	if (!Placed) return false;

	auto Resource = *Placed;
	Resource.Growth = InGrowth;
	return AddResource(Resource, InContext);
}

bool UResourceSubsystem::SetGrowth(const FIntPoint& InTile, float InGrowth)
{
	auto* Resource = Resources.Find(InTile);
	if (!Resource) return false;
	if (Resource->Growth == InGrowth) return true;

	Resource->Growth = InGrowth;
	const FIntPoint Changed[] = { InTile };
	OnResourcesChanged.Broadcast(TConstArrayView<FIntPoint>(Changed));
	return true;
}

void UResourceSubsystem::RemoveAll()
{
	if (Resources.IsEmpty() && Generated.IsEmpty()) return;
	Resources.Reset();
	Generated.Reset();
	OnResourcesReset.Broadcast();
}

void UResourceSubsystem::HandleTileChanged(const FTileChange& InChange)
{
	if (bChangingTiles || !Resources.Contains(InChange.Coordinates)) return;

	// Someone else changed the ground under a resource: it goes when the tile can no longer hold it.
	if (ResourceRules::CanStandOn(InChange.After) && InChange.After.HasFlag(ETileFlags::Occupied)) return;

	Resources.Remove(InChange.Coordinates);
	const FIntPoint Changed[] = { InChange.Coordinates };
	OnResourcesChanged.Broadcast(TConstArrayView<FIntPoint>(Changed));
}

void UResourceSubsystem::HandleWorldReset()
{
	RemoveAll();
	// The tiles come from the village plan again once the new map is laid out.
	KeepClear.Reset();
	Treeless.Reset();
}
