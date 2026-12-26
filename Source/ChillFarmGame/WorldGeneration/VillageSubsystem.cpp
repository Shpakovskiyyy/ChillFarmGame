#include "VillageSubsystem.h"

#include "CraftBook.h"
#include "ResourceSubsystem.h"
#include "TileMutation.h"
#include "TileMutationHistory/ETileMutationSource.h"
#include "TileWorldSubsystem.h"
#include "VillageGround.h"
#include "VillageLifeSubsystem.h"
#include "VillagerPosts.h"
#include "Engine/World.h"
#include "UObject/UObjectIterator.h"


DEFINE_LOG_CATEGORY_STATIC(LogCFGVillagePlan, Log, All);


void UVillageSubsystem::IndexPlan()
{
	BuildingOf.Reset();
	YardTiles.Reset();
	for (int32 VillageIndex = 0; VillageIndex < Villages.Num(); ++VillageIndex)
	{
		const auto& Buildings = Villages[VillageIndex].Buildings;
		for (int32 BuildingIndex = 0; BuildingIndex < Buildings.Num(); ++BuildingIndex)
		{
			for (int32 Y = 0; Y < Buildings[BuildingIndex].Size.Y; ++Y)
			{
				for (int32 X = 0; X < Buildings[BuildingIndex].Size.X; ++X)
				{
					const auto Tile = Buildings[BuildingIndex].NW + FIntPoint(X, Y);
					BuildingOf.Add(Tile, TPair<int32, int32>(VillageIndex, BuildingIndex));
				}
			}
		}
	}
	for (const auto& Village : Villages)
	{
		YardTiles.Append(Village.Fences);
		YardTiles.Append(Village.Gardens);
		if (Village.Tree != FIntPoint::NoneValue) YardTiles.Add(Village.Tree);
	}
}

void UVillageSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Collection.InitializeDependency<UResourceSubsystem>();
	if (auto* Tiles = Collection.InitializeDependency<UTileWorldSubsystem>()) BindToTileWorld(*Tiles);
}

void UVillageSubsystem::Deinitialize()
{
	UnbindFromTileWorld();
	Super::Deinitialize();
}

void UVillageSubsystem::BindToTileWorld(UTileWorldSubsystem& InTileWorld)
{
	if (TileWorld.Get() == &InTileWorld) return;
	UnbindFromTileWorld();

	TileWorld = &InTileWorld;
	Resources = FindResourceSubsystem(InTileWorld);

	InTileWorld.OnWorldCleared.AddUObject(this, &UVillageSubsystem::HandleWorldReset);
	InTileWorld.OnWorldRebuilt.AddUObject(this, &UVillageSubsystem::HandleWorldReset);
}

void UVillageSubsystem::UnbindFromTileWorld()
{
	if (auto* Tiles = TileWorld.Get())
	{
		Tiles->OnWorldCleared.RemoveAll(this);
		Tiles->OnWorldRebuilt.RemoveAll(this);
	}
	TileWorld.Reset();
	Resources.Reset();
	HandleWorldReset();
}

// The resource subsystem that keeps the tiles of InTileWorld in step. The live subsystems of a world
// are found through the world's collection; a NewObject'd one (no UWorld) is found by iterating, so a
// spec can wire it like the generator does.
UResourceSubsystem* UVillageSubsystem::FindResourceSubsystem(const UTileWorldSubsystem& InTileWorld) const
{
	if (const auto* World = InTileWorld.GetWorld()) return World->GetSubsystem<UResourceSubsystem>();

	for (TObjectIterator<UResourceSubsystem> It; It; ++It)
	{
		auto* Candidate = *It;
		if (Candidate && Candidate->GetTileWorld() == &InTileWorld) return Candidate;
	}
	return nullptr;
}

void UVillageSubsystem::BuildPlan(const FTileGrid& InGrid, TConstArrayView<FIntPoint> InCentres, int32 InSeed,
	TConstArrayView<FIntPoint> InReserved, const FTownPlan* InTown)
{
	auto* ResourceWorld = Resources.Get();
	TArray<FIntPoint> ResourceTiles;
	if (ResourceWorld) ResourceWorld->GetResources().GetKeys(ResourceTiles);

	auto Result = VillagePlan::Plan(InGrid, InCentres, InSeed, ResourceTiles, InReserved, InTown);
	Villages = MoveTemp(Result.Villages);
	IndexPlan();
	// The first one is where the farmer knows the people.
	auto* Life = GetWorld() ? GetWorld()->GetSubsystem<UVillageLifeSubsystem>() : nullptr;
	if (Life && !Villages.IsEmpty()) Life->SetResidents(VillagePosts::GetVillagerCount(Villages[0]));
	for (int32 Index = 0; Index < Villages.Num(); ++Index)
	{
		FString Buildings;
		for (const auto& Building : Villages[Index].Buildings)
		{
			Buildings += FString::Printf(TEXT(" %s %d"), *StaticEnum<EVillageBuildingKind>()->GetNameStringByValue(static_cast<int64>(Building.Kind)), Building.Size.X);
		}
		UE_LOG(LogCFGVillagePlan, Log, TEXT("Village %d at %s, %d buildings (kind, side):%s"), Index, *Villages[Index].Centre.ToString(), Villages[Index].Buildings.Num(), *Buildings);
	}

	FTileChangeContext Context;
	Context.Source = ETileMutationSource::WorldGeneration;
	Context.Step = TEXT("Village plan");

	// Removing a resource clears Occupied, so mark the footprints afterwards.
	if (ResourceWorld)
	{
		for (const auto& Tile : Result.ResourcesToClear) ResourceWorld->RemoveResource(Tile, Context);

		// Doors and the well stay free of resources: remove what stands on them, then hand the set
		// over so nothing new can be added there.
		TArray<FVillageBuilding> AllBuildings;
		for (const auto& Village : Villages) AllBuildings.Append(Village.Buildings);

		auto Keep = VillageGround::GetTiles(AllBuildings, InGrid.GetSize());
		Keep.Append(VillageGround::GetDoorways(AllBuildings, InGrid.GetSize()));
		for (const auto& Village : Villages)
		{
			for (const auto* Ground : { &Village.OpenGround, &Village.Gardens, &Village.Fences }) Keep.Append(*Ground);
		}
		for (const auto& Tile : Keep) ResourceWorld->RemoveResource(Tile, Context);
		ResourceWorld->SetKeepClear(Keep);

		// Bushes and rocks may stay, and the farmer may still build there.
		const auto& Book = UCraftBook::Get();
		const auto Clearing = VillageGround::GetClearing(AllBuildings, InGrid.GetSize());
		ResourceWorld->AddTreeless(Clearing);
		for (const auto& Tile : Clearing)
		{
			if (Book.IsTree(ResourceWorld->FindResource(Tile))) ResourceWorld->RemoveResource(Tile, Context);
		}
	}

	auto* Tiles = TileWorld.Get();
	if (!Tiles || BuildingOf.IsEmpty()) return;
	TArray<FIntPoint> Occupied;
	BuildingOf.GetKeys(Occupied);
	Occupied.Append(YardTiles.Array());
	Tiles->MutateTiles(Occupied, FTileMutation().SetFlag(ETileFlags::Occupied, true), Context);
}

const FVillageBuilding* UVillageSubsystem::FindBuilding(const FIntPoint& InTile) const
{
	if (const auto* Found = BuildingOf.Find(InTile))
	{
		const auto& Village = Villages[Found->Key];
		return &Village.Buildings[Found->Value];
	}
	return nullptr;
}

void UVillageSubsystem::HandleWorldReset()
{
	Villages.Reset();
	BuildingOf.Reset();
	YardTiles.Reset();
}
