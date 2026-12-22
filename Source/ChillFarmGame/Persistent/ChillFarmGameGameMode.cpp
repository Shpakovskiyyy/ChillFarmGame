#include "ChillFarmGameGameMode.h"

#include "ChillFarmGamePlayerController.h"
#include "ChillFarmGameCharacter.h"
#include "FarmStation.h"
#include "FarmSaveSubsystem.h"
#include "AnimalSubsystem.h"
#include "AnimalWalk.h"
#include "PlaceableSubsystem.h"
#include "ResourceSubsystem.h"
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
	// New Game from the main menu starts a fresh farm; the old save stays until the first autosave.
	const auto bNewGame = UGameplayStatics::HasOption(OptionsString, TEXT("NewGame"));
	if (Save && !bNewGame && Save->LoadOnStart(SavedPlayer))
	{
		if (bHasHome) SpawnStations(Home);
		SpawnVillages();
		RestartPlayerAtTransform(Controller, SavedPlayer);
		return;
	}

	const auto* TileWorld = GetWorld()->GetSubsystem<UTileWorldSubsystem>();
	const auto* PawnClass = GetDefaultPawnClassForController(Controller);
	const auto* Tile = bHasHome && TileWorld ? TileWorld->GetGrid().FindTile(Home) : nullptr;
	if (!Tile || !PawnClass)
	{
		SpawnVillages();
		RestartPlayer(Controller);
		return;
	}

	SpawnStations(Home);
	SpawnVillages();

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
	auto IsGoodSpot = [&Grid, ResourceWorld, PlaceableWorld, VillageWorld](const FIntPoint& InTile)
	{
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
	constexpr int32 StationSearchRadiusTiles = 6;
	struct FPlan { EFarmStationKind Kind; FIntPoint Offset; };
	const FPlan Plans[] = {
		{ EFarmStationKind::Bed,         FIntPoint(0, StationRowOffsetTiles) },
		{ EFarmStationKind::ShippingBin, FIntPoint(StationSideOffsetTiles, StationRowOffsetTiles) },
		{ EFarmStationKind::SeedStall,   FIntPoint(-StationSideOffsetTiles, StationRowOffsetTiles) },
		// The later ones last, in the order they came, so they never move the others on a farm that had only those.
		{ EFarmStationKind::Workbench,   FIntPoint(2 * StationSideOffsetTiles, StationRowOffsetTiles) },
		{ EFarmStationKind::Bank,        FIntPoint(-2 * StationSideOffsetTiles, StationRowOffsetTiles) },
	};
	TSet<FIntPoint> Taken;
	TArray<FIntPoint> Occupy;
	for (const auto& Plan : Plans)
	{
		const auto Wanted = InHome + Plan.Offset;
		TOptional<FIntPoint> Spot;
		for (int32 Ring = 0; Ring <= StationSearchRadiusTiles && !Spot.IsSet(); ++Ring)
		{
			for (int32 Y = -Ring; Y <= Ring && !Spot.IsSet(); ++Y)
			{
				for (int32 X = -Ring; X <= Ring && !Spot.IsSet(); ++X)
				{
					if (FMath::Max(FMath::Abs(X), FMath::Abs(Y)) != Ring) continue;
					const auto Candidate = Wanted + FIntPoint(X, Y);
					if (Candidate != InHome && !Taken.Contains(Candidate) && IsGoodSpot(Candidate)) Spot = Candidate;
				}
			}
		}
		if (!Spot.IsSet())
		{
			UE_LOG(LogCFGGameMode, Warning, TEXT("No flat land near (%d, %d) for the %s"), Wanted.X, Wanted.Y, *FarmStations::GetName(Plan.Kind).ToString());
			continue;
		}

		Taken.Add(Spot.GetValue());
		const auto& Tile = *Grid.FindTile(Spot.GetValue());
		const FTransform Transform(TileWorld->GetLayout().TileCenter(Spot.GetValue(), TileData::GetTopLevel(Tile)));
		if (auto* Station = GetWorld()->SpawnActorDeferred<AFarmStation>(AFarmStation::StaticClass(), Transform))
		{
			Station->SetKind(Plan.Kind);
			Station->FinishSpawning(Transform);
		}
		if (!Tile.HasFlag(ETileFlags::Occupied)) Occupy.Add(Spot.GetValue());
	}

	// The henhouse after all of them, so it never moves one on an older farm. Its ground is kept free from the
	// first day, before it is built.
	if (auto* Animals = GetWorld()->GetSubsystem<UAnimalSubsystem>())
	{
		constexpr int32 HenhouseSideOffsetTiles = -7;
		constexpr int32 HenhouseSearchRadiusTiles = 12;
		// It is big enough to block a village door or the well, so it keeps off their ground too.
		auto IsFree = [&IsGoodSpot, &Taken, &InHome, ResourceWorld](const FIntPoint& InTile)
		{
			if (InTile == InHome || Taken.Contains(InTile) || (ResourceWorld && ResourceWorld->GetKeepClear().Contains(InTile))) return false;
			return IsGoodSpot(InTile);
		};
		auto Corner = Animals->GetYard().HouseTile;
		if (Corner != FIntPoint::NoneValue && ResourceWorld)
		{
			// A tree felled before the lot was chosen stands again after a load. The saved lot was free, so the tree goes.
			FTileChangeContext Context;
			Context.Source = ETileMutationSource::SaveGame;
			Context.Step = TEXT("ClearHenhouseLot");
			Context.Instigator = this;
			for (const auto& Tile : HenhouseLot::GetTiles(Corner)) ResourceWorld->RemoveResource(Tile, Context);
		}
		if (Corner == FIntPoint::NoneValue || !HenhouseLot::Fits(Grid, Corner, IsFree))
		{
			Corner = HenhouseLot::Find(Grid, InHome + FIntPoint(HenhouseSideOffsetTiles, StationRowOffsetTiles), HenhouseSearchRadiusTiles, IsFree);
		}
		Animals->Change([&Corner](FAnimalYard& InOutYard) { InOutYard.HouseTile = Corner; return true; });
		if (Corner == FIntPoint::NoneValue)
		{
			UE_LOG(LogCFGGameMode, Warning, TEXT("No flat land near (%d, %d) for the henhouse"), InHome.X, InHome.Y);
		}
		else
		{
			UE_LOG(LogCFGGameMode, Log, TEXT("The henhouse's lot is at (%d, %d)"), Corner.X, Corner.Y);
			for (const auto& Tile : HenhouseLot::GetTiles(Corner)) if (!Grid.FindTile(Tile)->HasFlag(ETileFlags::Occupied)) Occupy.Add(Tile);
			const auto Front = Corner + HenhouseLot::GetFrontOffset();
			const FTransform Transform(TileWorld->GetLayout().TileCenter(Front, Grid.FindTile(Front)->Height));
			if (auto* Station = GetWorld()->SpawnActorDeferred<AFarmStation>(AFarmStation::StaticClass(), Transform))
			{
				Station->SetKind(EFarmStationKind::Henhouse);
				Station->FinishSpawning(Transform);
			}
		}
		Animals->StartActors();
	}

	// Nothing can be tilled or planted under a station.
	if (Occupy.IsEmpty()) return;

	FTileChangeContext Context;
	Context.Source = ETileMutationSource::Gameplay;
	Context.Step = TEXT("PlaceStation");
	Context.Instigator = this;
	TileWorld->MutateTiles(Occupy, FTileMutation().SetFlag(ETileFlags::Occupied, true), Context);
}
