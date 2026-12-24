#include "BridgeSubsystem.h"

#include "ResourceSubsystem.h"
#include "TileGrid.h"
#include "TileMutation.h"
#include "TileMutationHistory/ETileMutationSource.h"
#include "TileVisualGrid.h"
#include "TileWorldSubsystem.h"

#include "Engine/World.h"
#include "EngineUtils.h"

DEFINE_LOG_CATEGORY_STATIC(LogCFGBridges, Log, All);


void UBridgeSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Collection.InitializeDependency<UResourceSubsystem>();
	auto* Tiles = Collection.InitializeDependency<UTileWorldSubsystem>();
	if (!Tiles) return;

	TileWorld = Tiles;
	Tiles->OnWorldCleared.AddUObject(this, &UBridgeSubsystem::HandleWorldReset);
	Tiles->OnWorldRebuilt.AddUObject(this, &UBridgeSubsystem::HandleWorldReset);
}

void UBridgeSubsystem::Deinitialize()
{
	if (auto* Tiles = TileWorld.Get())
	{
		Tiles->OnWorldCleared.RemoveAll(this);
		Tiles->OnWorldRebuilt.RemoveAll(this);
	}
	Super::Deinitialize();
}

void UBridgeSubsystem::HandleWorldReset()
{
	Bridges.Reset();
	Repaired.Reset();
}

void UBridgeSubsystem::BuildPlan(const FTileGrid& InGrid, int32 InSeed, TConstArrayView<FIntPoint> InReserved)
{
	const auto Start = FPlatformTime::Seconds();
	auto* Resources = GetWorld() ? GetWorld()->GetSubsystem<UResourceSubsystem>() : nullptr;
	TSet<FIntPoint> Blocked;
	if (Resources) Blocked = Resources->GetKeepClear();
	for (const auto& Tile : InReserved) Blocked.Add(Tile);

	Repaired.Reset();
	Bridges = BridgePlan::Plan(InGrid, InSeed, Blocked);
	constexpr double MsPerSecond = 1000.0;
	UE_LOG(LogCFGBridges, Log, TEXT("%d old bridges, planned in %.0f ms"), Bridges.Num(), (FPlatformTime::Seconds() - Start) * MsPerSecond);
	if (!Resources || Bridges.IsEmpty()) return;

	FTileChangeContext Context;
	Context.Source = ETileMutationSource::WorldGeneration;
	Context.Step = TEXT("Bridge plan");
	auto Keep = Resources->GetKeepClear();
	for (const auto& Bridge : Bridges)
	{
		// And the tiles one walks onto the banks from.
		auto Clear = Bridge.GetBankTiles();
		Clear.Append({ Bridge.First - Bridge.Along, Bridge.First - Bridge.Along + Bridge.GetSide(),
			Bridge.GetFarBank() + Bridge.Along, Bridge.GetFarBank() + Bridge.Along + Bridge.GetSide() });
		for (const auto& Tile : Clear)
		{
			Resources->RemoveResource(Tile, Context);
			Keep.Add(Tile);
		}
	}
	Resources->SetKeepClear(MoveTemp(Keep));
}

bool UBridgeSubsystem::Repair(int32 InBridge)
{
	if (!Bridges.IsValidIndex(InBridge) || IsRepaired(InBridge)) return false;
	Repaired.Add(Bridges[InBridge].First);
	OpenWater();
	OnChanged.Broadcast();
	return true;
}

TArray<FIntPoint> UBridgeSubsystem::GetRepaired() const
{
	TArray<FIntPoint> Tiles;
	for (const auto& Bridge : Bridges) if (Repaired.Contains(Bridge.First)) Tiles.Add(Bridge.First);
	return Tiles;
}

void UBridgeSubsystem::Restore(const TArray<FIntPoint>& InRepaired)
{
	Repaired.Reset();
	for (const auto& Bridge : Bridges) if (InRepaired.Contains(Bridge.First)) Repaired.Add(Bridge.First);
	OpenWater();
	OnChanged.Broadcast();
}

void UBridgeSubsystem::Show(TArray<FBridgeSite> InBridges, const TArray<FIntPoint>& InRepaired)
{
	Bridges = MoveTemp(InBridges);
	Repaired.Reset();
	for (const auto& Bridge : Bridges) if (InRepaired.Contains(Bridge.First)) Repaired.Add(Bridge.First);
}

void UBridgeSubsystem::OpenWater() const
{
	TSet<FIntPoint> Tiles;
	for (const auto& Bridge : Bridges) if (Repaired.Contains(Bridge.First)) Tiles.Append(Bridge.GetWaterTiles());
	for (TActorIterator<ATileVisualGrid> It(GetWorld()); It; ++It) It->SetOpenWater(Tiles);
}
