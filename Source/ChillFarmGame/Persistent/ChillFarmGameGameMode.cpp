#include "ChillFarmGameGameMode.h"

#include "ChillFarmGamePlayerController.h"
#include "ChillFarmGameCharacter.h"
#include "FarmStation.h"
#include "FarmSaveSubsystem.h"
#include "AnimalSubsystem.h"
#include "Bridge.h"
#include "BridgeSubsystem.h"
#include "MarketSubsystem.h"
#include "MineSubsystem.h"
#include "PlaceableSubsystem.h"
#include "ResourceSubsystem.h"
#include "StationLot.h"
#include "StationLots.h"
#include "VillageGround.h"
#include "CraftBook.h"
#include "StationPlaces.h"
#include "TileWorldGenerator.h"
#include "TileWorldSubsystem.h"
#include "Village.h"
#include "VillageSubsystem.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogCFGGameMode, Log, Log)

AChillFarmGameGameMode::AChillFarmGameGameMode()
{
	// use our custom PlayerController class
	PlayerControllerClass = AChillFarmGamePlayerController::StaticClass();

	// set default pawn class to our Blueprinted character
	static ConstructorHelpers::FClassFinder<APawn> PlayerPawnBPClass(TEXT("/Game/ChillFarmGame/Blueprints/BP_CFG_Character"));
	if (PlayerPawnBPClass.Class)
	{
		DefaultPawnClass = PlayerPawnBPClass.Class;
	}
	else
	{
		UE_LOG(LogCFGGameMode, Error, TEXT("'%s' Failed to find BP_CFG_Character blueprint class"), *GetNameSafe(this))
	}

	// set default controller to our Blueprinted controller
	static ConstructorHelpers::FClassFinder<APlayerController> PlayerControllerBPClass(TEXT("/Game/ChillFarmGame/Blueprints/BP_CFG_PlayerController"));
	if (PlayerControllerBPClass.Class)
	{
		PlayerControllerClass = PlayerControllerBPClass.Class;
	}
	else
	{
		UE_LOG(LogCFGGameMode, Error, TEXT("'%s' Failed to find BP_CFG_PlayerController blueprint class"), *GetNameSafe(this))
	}

	bStartPlayersAsSpectators = true;
}

void AChillFarmGameGameMode::BeginPlay()
{
	Super::BeginPlay();

	auto* Actor = UGameplayStatics::GetActorOfClass(this, ATileWorldGenerator::StaticClass());
	auto* WorldGenerator = Cast<ATileWorldGenerator>(Actor);
	if (!ensureMsgf(WorldGenerator, TEXT("No TileWorldGenerator found on the map")))
	{
		// Nothing to wait for: the player may still appear.
		bTerrainReady = true;
		return;
	}
	WorldGenerator->GetOnTerrainGenerated().AddUObject(this, &AChillFarmGameGameMode::BeginPlayDeferred);
	if (!UGameplayStatics::HasOption(OptionsString, TEXT("NewGame"))) WorldGenerator->ContinueSavedFarm();
	WorldGenerator->GenerateWorld();
}

bool AChillFarmGameGameMode::PlayerCanRestart_Implementation(APlayerController* Player)
{
	// A spectator can request a restart before the first map is ready.
	return bTerrainReady && Super::PlayerCanRestart_Implementation(Player);
}

void AChillFarmGameGameMode::BeginPlayDeferred()
{
	bTerrainReady = true;
	auto* Controller = GetWorld()->GetFirstPlayerController();
	if (!Controller) return;

	FIntPoint Home;
	const auto bHasHome = FindHomeTile(Controller, Home);

	// A saved farm goes onto the freshly generated map before the player appears, and the player
	// continues where they saved. Stations come after the load, so they see the loaded tiles.
	FTransform SavedPlayer;
	auto* Save = GetWorld()->GetSubsystem<UFarmSaveSubsystem>();
	// New Game from the main menu starts a fresh farm; the first autosave moves the old one to a slot of its own.
	const auto bNewGame = UGameplayStatics::HasOption(OptionsString, TEXT("NewGame"));
	if (Save && !bNewGame && Save->LoadOnStart(SavedPlayer))
	{
		if (bHasHome) SpawnStations(Home);
		SpawnVillages();
		SpawnBridges();
		SpawnMarket();
		RestartPlayerAtTransform(Controller, KeepOffStations(SavedPlayer));
		return;
	}

	const auto* TileWorld = GetWorld()->GetSubsystem<UTileWorldSubsystem>();
	const auto* PawnClass = GetDefaultPawnClassForController(Controller);
	const auto* Tile = bHasHome && TileWorld ? TileWorld->GetGrid().FindTile(Home) : nullptr;
	if (!Tile || !PawnClass)
	{
		SpawnVillages();
		SpawnBridges();
		SpawnMarket();
		RestartPlayer(Controller);
		return;
	}

	SpawnStations(Home);
	SpawnVillages();
	SpawnBridges();
	SpawnMarket();

	// The PlayerStart is placed by hand, but the ground under it depends on the generated elevation.
	// Stand the pawn in the middle of the home tile, on its top: a raised tile under the start, or a
	// higher neighbour next to it, would otherwise block the spawn.
	constexpr auto SpawnClearance = 2.0;
	// The top of the tile, so a slope's surface is never above the spawn point.
	auto Location = TileWorld->GetLayout().TileCenter(Home, TileData::GetTopLevel(*Tile));
	Location.Z += PawnClass->GetDefaultObject<APawn>()->GetDefaultHalfHeight() + SpawnClearance;
	const auto* Start = FindPlayerStart(Controller);
	const FTransform SpawnTransform(FRotator(0.0, Start ? Start->GetActorRotation().Yaw : 0.0, 0.0), Location);

	RestartPlayerAtTransform(Controller, SpawnTransform);
}

bool AChillFarmGameGameMode::FindHomeTile(AController* InController, FIntPoint& OutTile) const
{
	const auto* TileWorld = GetWorld()->GetSubsystem<UTileWorldSubsystem>();
	if (!TileWorld || !TileWorld->HasTiles()) return false;

	// A farm site picked in the Tile Inspector wins over the PlayerStart: the player starts in the
	// middle of their farm.
	const auto* Generator = Cast<ATileWorldGenerator>(UGameplayStatics::GetActorOfClass(this, ATileWorldGenerator::StaticClass()));
	FTileFarmSite FarmSite;
	if (Generator && Generator->FindChosenFarmSite(TileWorld->GetGrid(), FarmSite))
	{
		OutTile = FarmSite.GetCenter();
		return TileWorld->GetGrid().FindTile(OutTile) != nullptr;
	}
	if (Generator && Generator->GetChosenFarmSite() != FIntPoint::NoneValue)
	{
		UE_LOG(LogCFGGameMode, Warning, TEXT("The chosen farm site at (%d, %d) is no longer flat land on this map, starting at the PlayerStart"),
			Generator->GetChosenFarmSite().X, Generator->GetChosenFarmSite().Y);
	}

	// A farm from before farm regions: the level's start as the save has it.
	if (Generator && TileWorld->GetGrid().FindTile(Generator->GetKeptHome().Start))
	{
		OutTile = Generator->GetKeptHome().Start;
		return true;
	}

	// FindPlayerStart is not const in the engine; it does not change the game mode.
	const auto* Start = const_cast<AChillFarmGameGameMode*>(this)->FindPlayerStart(InController);
	return Start && TileWorld->FindTileAt(Start->GetActorLocation(), &OutTile);
}

void AChillFarmGameGameMode::SpawnVillages()
{
	for (const auto& Village : Villages) if (Village) Village->Destroy();
	Villages.Reset();

	const auto* TileWorld = GetWorld()->GetSubsystem<UTileWorldSubsystem>();
	const auto* VillageWorld = GetWorld()->GetSubsystem<UVillageSubsystem>();
	if (!TileWorld || !TileWorld->HasTiles() || !VillageWorld) return;

	const auto& Grid = TileWorld->GetGrid();
	for (const auto& Plan : VillageWorld->GetVillages())
	{
		const FTransform Transform(Grid.GetLayout().TileCenter(Plan.Centre, Grid.GetTile(Plan.Centre).Height));
		auto* Village = GetWorld()->SpawnActor<AVillage>(AVillage::StaticClass(), Transform);
		if (!Village) continue;

		// The first is the one near the farm.
		Village->Build(Plan, Villages.IsEmpty());
		Villages.Add(Village);
	}
	UE_LOG(LogCFGGameMode, Log, TEXT("%d villages"), Villages.Num());
}

void AChillFarmGameGameMode::SpawnMarket()
{
	if (Market) Market->Destroy();
	Market = nullptr;

	auto* TileWorld = GetWorld()->GetSubsystem<UTileWorldSubsystem>();
	const auto* VillageWorld = GetWorld()->GetSubsystem<UVillageSubsystem>();
	auto* ResourceWorld = GetWorld()->GetSubsystem<UResourceSubsystem>();
	const auto* PlaceableWorld = GetWorld()->GetSubsystem<UPlaceableSubsystem>();
	if (!TileWorld || !TileWorld->HasTiles() || !VillageWorld || VillageWorld->GetVillages().IsEmpty()) return;

	auto* MarketWorld = GetWorld()->GetSubsystem<UMarketSubsystem>();
	if (!MarketWorld) return;
	const auto& Grid = TileWorld->GetGrid();
	auto Place = [this, TileWorld, ResourceWorld, MarketWorld, &Grid](const FIntPoint& InSpot)
	{
		FTileChangeContext Context;
		Context.Source = ETileMutationSource::Gameplay;
		Context.Step = TEXT("PlaceStation");
		Context.Instigator = this;
		if (ResourceWorld) ResourceWorld->RemoveResource(InSpot, Context);
		TileWorld->MutateTile(InSpot, FTileMutation().SetFlag(ETileFlags::Occupied, true), Context);
		MarketWorld->SetTile(InSpot);
		UE_LOG(LogCFGGameMode, Log, TEXT("The market stall is at (%d, %d)"), InSpot.X, InSpot.Y);

		const FTransform Transform(TileWorld->GetLayout().TileCenter(InSpot, Grid.FindTile(InSpot)->Height));
		Market = GetWorld()->SpawnActorDeferred<AFarmStation>(AFarmStation::StaticClass(), Transform);
		if (!Market) return;
		Market->SetKind(EFarmStationKind::Market);
		Market->FinishSpawning(Transform);
	};

	// Where it was before, whatever grew there since.
	const auto Known = MarketWorld->GetMarket().Tile;
	if (const auto* Tile = Grid.FindTile(Known); Tile && !Tile->IsSlope() && !Tile->IsWater() && !VillageWorld->FindBuilding(Known))
	{
		Place(Known);
		return;
	}

	// The first time: on the free ground nearest the middle of the village, off the doors, the wells, the roads and,
	// in case the farm is next to it, everything that stands there.
	constexpr int32 SearchRadiusTiles = 16;
	const auto Centre = VillageWorld->GetVillages()[0].Centre;
	auto IsFree = [&](const FIntPoint& InTile)
	{
		const auto* Tile = Grid.FindTile(InTile);
		if (!Tile || !Tile->IsGenerated() || Tile->IsSlope() || Tile->HasFlag(ETileFlags::Occupied) || VillageWorld->FindBuilding(InTile)) return false;
		if (ResourceWorld && (ResourceWorld->HasResource(InTile) || ResourceWorld->GetKeepClear().Contains(InTile))) return false;
		if (PlaceableWorld && PlaceableWorld->HasThing(InTile)) return false;
		return Tile->Type == ETileType::Grass || Tile->Type == ETileType::Dirt || Tile->Type == ETileType::Sand;
	};
	for (int32 Ring = 0; Ring <= SearchRadiusTiles; ++Ring)
	{
		for (int32 Y = -Ring; Y <= Ring; ++Y)
		{
			for (int32 X = -Ring; X <= Ring; ++X)
			{
				const auto Spot = Centre + FIntPoint(X, Y);
				if (FMath::Max(FMath::Abs(X), FMath::Abs(Y)) != Ring || !IsFree(Spot)) continue;
				Place(Spot);
				return;
			}
		}
	}
	UE_LOG(LogCFGGameMode, Warning, TEXT("No free ground near (%d, %d) for the market stall"), Centre.X, Centre.Y);
}

void AChillFarmGameGameMode::SpawnBridges()
{
	for (const auto& Bridge : Bridges) if (Bridge) Bridge->Destroy();
	Bridges.Reset();

	const auto* TileWorld = GetWorld()->GetSubsystem<UTileWorldSubsystem>();
	const auto* BridgeWorld = GetWorld()->GetSubsystem<UBridgeSubsystem>();
	if (!TileWorld || !TileWorld->HasTiles() || !BridgeWorld) return;

	const auto& Sites = BridgeWorld->GetBridges();
	for (int32 Index = 0; Index < Sites.Num(); ++Index)
	{
		auto* Bridge = GetWorld()->SpawnActor<ABridge>();
		if (!Bridge) continue;
		Bridge->Build(Sites[Index], Index, TileWorld->GetGrid());
		Bridges.Add(Bridge);
	}
}

FTransform AChillFarmGameGameMode::KeepOffStations(const FTransform& InPlayer) const
{
	const auto* TileWorld = GetWorld()->GetSubsystem<UTileWorldSubsystem>();
	FIntPoint Standing = FIntPoint::NoneValue;
	const auto* Under = TileWorld ? TileWorld->FindTileAt(InPlayer.GetLocation(), &Standing) : nullptr;
	if (!Under || !StationGround.Contains(Standing)) return InPlayer;

	// The mine's room is under the same tiles.
	constexpr double SameLevelDistance = 300.0;
	const auto& Layout = TileWorld->GetLayout();
	const auto Ground = Layout.TileCenter(Standing, Under->Height);
	if (FMath::Abs(InPlayer.GetLocation().Z - Ground.Z) > SameLevelDistance) return InPlayer;

	const auto Free = StationLot::FindStandingTile(TileWorld->GetGrid(), Standing);
	if (Free == FIntPoint::NoneValue) return InPlayer;

	auto Moved = InPlayer;
	Moved.AddToTranslation(Layout.TileCenter(Free, Under->Height) - FVector(InPlayer.GetLocation().X, InPlayer.GetLocation().Y, Ground.Z));
	UE_LOG(LogCFGGameMode, Log, TEXT("The farmer stood where a station is now, and continues at (%d, %d)"), Free.X, Free.Y);
	return Moved;
}

void AChillFarmGameGameMode::SpawnStations(const FIntPoint& InHome)
{
	// Stations placed by hand in the level win.
	if (UGameplayStatics::GetActorOfClass(this, AFarmStation::StaticClass())) return;

	auto* TileWorld = GetWorld()->GetSubsystem<UTileWorldSubsystem>();
	if (!TileWorld || !TileWorld->HasTiles()) return;
	const auto& Grid = TileWorld->GetGrid();

	// A spot is flat dry land that is not farmed or a road, with no tree, rock, placed thing or village building on it.
	// Occupied alone is fine: that is a station's own tile from a loaded save.
	auto* ResourceWorld = GetWorld()->GetSubsystem<UResourceSubsystem>();
	const auto* PlaceableWorld = GetWorld()->GetSubsystem<UPlaceableSubsystem>();
	const auto* VillageWorld = GetWorld()->GetSubsystem<UVillageSubsystem>();
	const auto* MarketWorld = GetWorld()->GetSubsystem<UMarketSubsystem>();
	const auto MarketTile = MarketWorld ? MarketWorld->GetMarket().Tile : FIntPoint::NoneValue;
	auto IsGoodSpot = [&Grid, &MarketTile, ResourceWorld, PlaceableWorld, VillageWorld](const FIntPoint& InTile)
	{
		if (InTile == MarketTile) return false;
		const auto* Tile = Grid.FindTile(InTile);
		if (!Tile || !Tile->IsGenerated() || Tile->IsSlope()) return false;
		if (ResourceWorld && ResourceWorld->HasResource(InTile)) return false;
		if (PlaceableWorld && PlaceableWorld->HasThing(InTile)) return false;
		if (VillageWorld && VillageWorld->FindBuilding(InTile)) return false;
		return Tile->Type == ETileType::Grass || Tile->Type == ETileType::Dirt || Tile->Type == ETileType::Sand;
	};

	// In a row three tiles behind the home tile, then the nearest good spot to that, ring by ring.
	constexpr int32 StationRowOffsetTiles = -3;
	constexpr int32 StationSideOffsetTiles = 2;
	constexpr int32 StallSideOffsetTiles = 3;
	constexpr int32 BankSideOffsetTiles = 6;
	constexpr int32 StationSearchRadiusTiles = 6;
	// OldOffset is where it was looked for before the stations had their full size.
	struct FPlan { EFarmStationKind Kind; FIntPoint Offset; FIntPoint OldOffset; };
	const FPlan Plans[] = {
		{ EFarmStationKind::Bed,         FIntPoint(0, StationRowOffsetTiles), FIntPoint(0, StationRowOffsetTiles) },
		{ EFarmStationKind::ShippingBin, FIntPoint(StationSideOffsetTiles, StationRowOffsetTiles), FIntPoint(StationSideOffsetTiles, StationRowOffsetTiles) },
		{ EFarmStationKind::SeedStall,   FIntPoint(-StallSideOffsetTiles, StationRowOffsetTiles), FIntPoint(-StationSideOffsetTiles, StationRowOffsetTiles) },
		// The later ones last, in the order they came, so they never move the others on a farm that had only those.
		{ EFarmStationKind::Workbench,   FIntPoint(2 * StationSideOffsetTiles, StationRowOffsetTiles), FIntPoint(2 * StationSideOffsetTiles, StationRowOffsetTiles) },
		{ EFarmStationKind::Bank,        FIntPoint(-BankSideOffsetTiles, StationRowOffsetTiles), FIntPoint(-2 * StationSideOffsetTiles, StationRowOffsetTiles) },
	};
	TArray<FIntPoint> Occupy;
	StationGround.Reset();

	// The lots that were chosen before, so a station that needs a new place does not take another one's.
	auto* Places = GetWorld()->GetSubsystem<UStationPlaces>();
	FStationLots Lots;
	auto Reserve = [&Lots](EFarmStationKind InKind, const FIntPoint& InCorner)
	{
		if (InCorner != FIntPoint::NoneValue) Lots.Add(InKind, InCorner);
	};
	if (Places) for (const auto& Place : Places->GetAll()) Reserve(Place.Key, Place.Value);
	if (const auto* Animals = GetWorld()->GetSubsystem<UAnimalSubsystem>())
	{
		Reserve(EFarmStationKind::Henhouse, Animals->GetYard().HouseTile);
		Reserve(EFarmStationKind::Barn, Animals->GetYard().BarnTile);
	}
	const auto* SavedMine = GetWorld()->GetSubsystem<UMineSubsystem>();
	if (SavedMine && SavedMine->GetSaved().Entrance != FIntPoint::NoneValue)
	{
		constexpr auto Mine = EFarmStationKind::MineEntrance;
		Reserve(Mine, SavedMine->GetSaved().Entrance - StationLot::GetFrontOffset(FarmStations::GetLotSize(Mine)));
	}

	// Reserves the lot and puts the station on the middle of its front row.
	auto Spawn = [&](EFarmStationKind InKind, const FIntPoint& InCorner)
	{
		const auto Size = FarmStations::GetLotSize(InKind);
		Lots.Add(InKind, InCorner);
		for (const auto& Tile : StationLot::GetTiles(InCorner, Size))
		{
			StationGround.Add(Tile);
			if (!Grid.GetTile(Tile).HasFlag(ETileFlags::Occupied)) Occupy.Add(Tile);
		}
		UE_LOG(LogCFGGameMode, Log, TEXT("Station %s: %dx%d tiles from (%d, %d)"), *UEnum::GetValueAsString(InKind), Size.X, Size.Y, InCorner.X, InCorner.Y);
		const auto Front = InCorner + StationLot::GetFrontOffset(Size);
		const FTransform Transform(TileWorld->GetLayout().TileCenter(Front, Grid.GetTile(Front).Height));
		auto* Station = GetWorld()->SpawnActorDeferred<AFarmStation>(AFarmStation::StaticClass(), Transform);
		if (!Station) return;
		Station->SetKind(InKind);
		Station->FinishSpawning(Transform);
	};
	// Trees and flowers on ground that was chosen on an earlier day make way.
	auto ClearLot = [&](EFarmStationKind InKind, const FIntPoint& InCorner)
	{
		if (!ResourceWorld) return;
		FTileChangeContext Context;
		Context.Source = ETileMutationSource::SaveGame;
		Context.Step = TEXT("ClearStationLot");
		Context.Instigator = this;
		for (const auto& Tile : StationLot::GetTiles(InCorner, FarmStations::GetLotSize(InKind))) ResourceWorld->RemoveResource(Tile, Context);
	};
	// A place that is chosen now: room to the other lots, and level ground in front that is on the map.
	auto HasRoom = [&Grid, &Lots](EFarmStationKind InKind, const FIntPoint& InCorner)
	{
		const auto* Tile = Grid.FindTile(InCorner);
		const auto* Step = Grid.FindTile(FStationLots::GetStepTile(InKind, InCorner));
		return Tile && Step && Step->IsGenerated() && !Step->IsWater() && Step->Height == Tile->Height && Lots.LeavesRoom(InKind, InCorner);
	};
	// Better a station in a tight spot than none.
	auto Choose = [&](EFarmStationKind InKind, const FIntPoint& InWanted, int32 InRadius, TFunctionRef<bool(const FIntPoint&)> InIsFree)
	{
		const auto Size = FarmStations::GetLotSize(InKind);
		const auto Roomy = StationLot::FindNear(InWanted, InRadius, [&](const FIntPoint& InCorner)
		{
			return HasRoom(InKind, InCorner) && StationLot::Fits(Grid, InCorner, Size, InIsFree);
		});
		return Roomy != FIntPoint::NoneValue ? Roomy : StationLot::Find(Grid, InWanted, Size, InRadius, InIsFree);
	};

	// On a farm from before the lots were saved, the one tile each stood on. All of them before any is moved.
	TMap<EFarmStationKind, FIntPoint> OldTiles;
	TSet<FIntPoint> OldTaken;
	for (const auto& Plan : Plans)
	{
		if (Places && Places->Find(Plan.Kind) != FIntPoint::NoneValue) continue;
		const auto Old = StationLot::FindNear(InHome + Plan.OldOffset, StationSearchRadiusTiles, [&](const FIntPoint& InTile)
		{
			return InTile != InHome && !OldTaken.Contains(InTile) && !Lots.Covers(InTile, Plan.Kind) && IsGoodSpot(InTile);
		});
		if (Old == FIntPoint::NoneValue) continue;
		OldTaken.Add(Old);
		if (Grid.GetTile(Old).HasFlag(ETileFlags::Occupied)) OldTiles.Add(Plan.Kind, Old);
	}

	for (const auto& Plan : Plans)
	{
		const auto Wanted = InHome + Plan.Offset;
		const auto Size = FarmStations::GetLotSize(Plan.Kind);
		const auto Front = StationLot::GetFrontOffset(Size);
		auto IsFree = [&](const FIntPoint& InTile)
		{
			return InTile != InHome && !Lots.Covers(InTile, Plan.Kind) && IsGoodSpot(InTile);
		};
		// A bigger lot could block a village door or the well, so it keeps off their ground.
		const auto bBig = Size.X * Size.Y > 1;
		auto IsFreeForLot = [&](const FIntPoint& InTile)
		{
			if (bBig && ResourceWorld && ResourceWorld->GetKeepClear().Contains(InTile)) return false;
			return IsFree(InTile);
		};
		auto Corner = Places ? Places->Find(Plan.Kind) : FIntPoint::NoneValue;
		// It grows where it stood, when that leaves the others their room. The ground in front was good enough before.
		if (const auto* Old = OldTiles.Find(Plan.Kind); Old && Lots.LeavesRoom(Plan.Kind, *Old - Front)) Corner = *Old - Front;
		if (Corner != FIntPoint::NoneValue) ClearLot(Plan.Kind, Corner);
		if (Corner == FIntPoint::NoneValue || !StationLot::Fits(Grid, Corner, Size, IsFreeForLot))
		{
			Corner = Choose(Plan.Kind, Wanted - Front, StationSearchRadiusTiles, IsFreeForLot);
		}
		if (Corner == FIntPoint::NoneValue)
		{
			UE_LOG(LogCFGGameMode, Warning, TEXT("No flat land near (%d, %d) for the %s"), Wanted.X, Wanted.Y, *FarmStations::GetName(Plan.Kind).ToString());
			continue;
		}
		if (Places) Places->Set(Plan.Kind, Corner);
		Spawn(Plan.Kind, Corner);
	}

	// The henhouse and then the barn after all of them, so neither moves one on an older farm. Their ground is kept
	// free from the first day, before they are built.
	if (auto* Animals = GetWorld()->GetSubsystem<UAnimalSubsystem>())
	{
		constexpr int32 HenhouseSideOffsetTiles = -10;
		constexpr int32 BarnSideOffsetTiles = 6;
		constexpr int32 LotSearchRadiusTiles = 12;
		// InSideOffset is where its west side goes. All fronts are in one row, whatever the depth.
		auto PlaceLot = [&](EFarmStationKind InKind, FIntPoint FAnimalYard::* InPlace, int32 InSideOffset)
		{
			constexpr int32 FrontRowOffsetTiles = StationRowOffsetTiles + 1;
			const auto Size = FarmStations::GetLotSize(InKind);
			const auto Name = FarmStations::GetName(InKind).ToString();
			auto IsFree = [&](const FIntPoint& InTile)
			{
				if (InTile == InHome || Lots.Covers(InTile, InKind) || (ResourceWorld && ResourceWorld->GetKeepClear().Contains(InTile))) return false;
				return IsGoodSpot(InTile);
			};
			auto Corner = Animals->GetYard().*InPlace;
			// A tree felled before the lot was chosen stands again after a load. The saved lot was free, so the tree goes.
			if (Corner != FIntPoint::NoneValue) ClearLot(InKind, Corner);
			if (Corner == FIntPoint::NoneValue || !StationLot::Fits(Grid, Corner, Size, IsFree))
			{
				const auto Wanted = InHome + FIntPoint(InSideOffset, FrontRowOffsetTiles - Size.Y + 1);
				Corner = Choose(InKind, Wanted, LotSearchRadiusTiles, IsFree);
			}
			Animals->Change([&Corner, InPlace](FAnimalYard& InOutYard) { InOutYard.*InPlace = Corner; return true; });
			if (Corner == FIntPoint::NoneValue)
			{
				UE_LOG(LogCFGGameMode, Warning, TEXT("No flat land near (%d, %d) for the %s"), InHome.X, InHome.Y, *Name);
				return;
			}

			UE_LOG(LogCFGGameMode, Log, TEXT("The %s's lot is at (%d, %d)"), *Name, Corner.X, Corner.Y);
			Spawn(InKind, Corner);
		};
		PlaceLot(EFarmStationKind::Henhouse, &FAnimalYard::HouseTile, HenhouseSideOffsetTiles);
		PlaceLot(EFarmStationKind::Barn, &FAnimalYard::BarnTile, BarnSideOffsetTiles);
		Animals->StartActors();
	}

	// The mine's entrance after everything else, for the same reason. The room below needs the map above it.
	{
		constexpr int32 MineOffsetTiles = 9;
		constexpr int32 MineSearchRadiusTiles = 24;
		const FIntPoint Room(MineFloor::HalfWidth, MineFloor::HalfDepth);
		// A home near the edge of the map would have the search start outside it.
		const auto Wanted = (InHome + FIntPoint(0, -MineOffsetTiles)).ComponentMax(Room).ComponentMin(Grid.GetSize() - Room - FIntPoint(1, 1));
		const auto Size = FarmStations::GetLotSize(EFarmStationKind::MineEntrance);
		const auto Front = StationLot::GetFrontOffset(Size);
		// Its rocks reach a little over its lot, so it keeps off the stations and the tile where a new farmer appears.
		auto IsFree = [&](const FIntPoint& InTile)
		{
			constexpr int32 HomeClearance = 2;
			const auto FromHome = InTile - InHome;
			if (FMath::Max(FMath::Abs(FromHome.X), FMath::Abs(FromHome.Y)) <= HomeClearance) return false;
			if (ResourceWorld && ResourceWorld->GetKeepClear().Contains(InTile)) return false;
			for (int32 Y = -1; Y <= 1; ++Y) for (int32 X = -1; X <= 1; ++X) if (Lots.Covers(InTile + FIntPoint(X, Y), EFarmStationKind::MineEntrance)) return false;
			return IsGoodSpot(InTile);
		};
		// The room below hangs under the entrance.
		auto Fits = [&](const FIntPoint& InEntrance)
		{
			return Grid.Contains(InEntrance - Room) && Grid.Contains(InEntrance + Room) && StationLot::Fits(Grid, InEntrance - Front, Size, IsFree);
		};
		auto* Mine = GetWorld()->GetSubsystem<UMineSubsystem>();
		// Where it was before. Trees and flowers that came since make way, as on the henhouse's lot.
		auto Entrance = Mine ? Mine->GetSaved().Entrance : FIntPoint::NoneValue;
		if (Entrance != FIntPoint::NoneValue) ClearLot(EFarmStationKind::MineEntrance, Entrance - Front);
		if (Entrance == FIntPoint::NoneValue || !Fits(Entrance)) Entrance = StationLot::FindNear(Wanted, MineSearchRadiusTiles, Fits);
		if (Entrance != FIntPoint::NoneValue)
		{
			Spawn(EFarmStationKind::MineEntrance, Entrance - Front);
			if (Mine) Mine->SetEntrance(Entrance);
			UE_LOG(LogCFGGameMode, Log, TEXT("The mine's entrance is at (%d, %d)"), Entrance.X, Entrance.Y);
		}
		else
		{
			UE_LOG(LogCFGGameMode, Warning, TEXT("No flat land near (%d, %d) for the mine"), Wanted.X, Wanted.Y);
		}
	}

	FTileChangeContext Context;
	Context.Source = ETileMutationSource::Gameplay;
	Context.Step = TEXT("PlaceStation");
	Context.Instigator = this;

	// No wild tree close to a building, as in the villages. What the farmer planted is a placed thing and stays.
	if (ResourceWorld)
	{
		const auto& Book = UCraftBook::Get();
		TSet<FIntPoint> Clearing;
		for (const auto& Lot : Lots.GetCorners())
		{
			const auto Size = FarmStations::GetLotSize(Lot.Key);
			if (Size.X * Size.Y == 1) continue;
			constexpr auto Around = VillageGround::ClearingTiles;
			Clearing.Append(StationLot::GetTiles(Lot.Value - FIntPoint(Around), Size + FIntPoint(2 * Around)));
		}
		for (const auto& Tile : Clearing) if (Book.IsTree(ResourceWorld->FindResource(Tile))) ResourceWorld->RemoveResource(Tile, Context);
		ResourceWorld->AddTreeless(Clearing);
	}

	// A station that had to move for its full size gives its old tile back.
	constexpr int32 FarthestStationTiles = BankSideOffsetTiles + StationSearchRadiusTiles;
	TArray<FIntPoint> Freed;
	for (const auto& Tile : StationLot::GetTiles(InHome - FIntPoint(FarthestStationTiles), FIntPoint(2 * FarthestStationTiles + 1)))
	{
		const auto* Data = Grid.FindTile(Tile);
		if (Data && Data->HasFlag(ETileFlags::Occupied) && !StationGround.Contains(Tile) && IsGoodSpot(Tile)) Freed.Add(Tile);
	}
	UE_LOG(LogCFGGameMode, Log, TEXT("%d old station tiles freed"), Freed.Num());
	if (!Freed.IsEmpty()) TileWorld->MutateTiles(Freed, FTileMutation().SetFlag(ETileFlags::Occupied, false), Context);

	// Nothing can be tilled or planted under a station.
	if (!Occupy.IsEmpty()) TileWorld->MutateTiles(Occupy, FTileMutation().SetFlag(ETileFlags::Occupied, true), Context);
}
