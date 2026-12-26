#include "FarmSaveSubsystem.h"

#include "AnimalSubsystem.h"
#include "BridgeSubsystem.h"
#include "MarketSubsystem.h"
#include "MineSubsystem.h"
#include "CropSubsystem.h"
#include "CropType.h"
#include "DayCycleSubsystem.h"
#include "FarmerComponent.h"
#include "FarmlandRevert.h"
#include "FarmStation.h"
#include "PathWearSubsystem.h"
#include "PlaceableSubsystem.h"
#include "ResourceSubsystem.h"
#include "ShippingSubsystem.h"
#include "StationPlaces.h"
#include "FarmSaveGame.h"
#include "FarmSaveMigration.h"
#include "SavedLand.h"
#include "TileReachability.h"
#include "TileWorldGenerator.h"
#include "TileWorldSubsystem.h"
#include "Village.h"
#include "VillageLifeSubsystem.h"
#include "VillageSubsystem.h"
#include "WeatherSubsystem.h"
#include "WildSubsystem.h"
#include "WorldGenerationVersion.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Crc.h"
#include "UObject/StrongObjectPtr.h"

DEFINE_LOG_CATEGORY(LogFarmSave);

const FString UFarmSaveSubsystem::DefaultSlot = TEXT("Farm");


namespace FarmSavePrivate
{
	const FName LoadStep(TEXT("Load"));

	TAutoConsoleVariable<bool> CVarAutosave(
		TEXT("CFG.Save.Autosave"),
		true,
		TEXT("Save the farm to the default slot every morning."));

	TAutoConsoleVariable<bool> CVarLoadOnStart(
		TEXT("CFG.Save.LoadOnStart"),
		true,
		TEXT("Load the default slot when play starts, if it exists and was made from this map's seed."));

	UFarmSaveSubsystem* FindSubsystem(UWorld* InWorld)
	{
		auto* Save = InWorld ? InWorld->GetSubsystem<UFarmSaveSubsystem>() : nullptr;
		if (!Save) UE_LOG(LogFarmSave, Warning, TEXT("No save system in this world: start Play first"));
		return Save;
	}

	FString SlotFromArgs(const TArray<FString>& InArgs)
	{
		return InArgs.IsEmpty() ? UFarmSaveSubsystem::DefaultSlot : InArgs[0];
	}

	FAutoConsoleCommandWithWorldAndArgs SaveCommand(
		TEXT("CFG.Save.Save"),
		TEXT("Saves the farm. Optional argument: the slot name (default Farm)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& InArgs, UWorld* InWorld)
		{
			if (auto* Save = FindSubsystem(InWorld)) Save->SaveToSlot(SlotFromArgs(InArgs));
		}));

	FAutoConsoleCommandWithWorldAndArgs LoadCommand(
		TEXT("CFG.Save.Load"),
		TEXT("Loads the farm. Optional argument: the slot name (default Farm)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& InArgs, UWorld* InWorld)
		{
			if (auto* Save = FindSubsystem(InWorld)) Save->LoadFromSlot(SlotFromArgs(InArgs));
		}));

	FAutoConsoleCommandWithWorldAndArgs DeleteCommand(
		TEXT("CFG.Save.Delete"),
		TEXT("Deletes a saved farm. Optional argument: the slot name (default Farm)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& InArgs, UWorld* InWorld)
		{
			if (auto* Save = FindSubsystem(InWorld)) Save->DeleteSlot(SlotFromArgs(InArgs));
		}));

	bool IsGenerationSource(ETileMutationSource InSource)
	{
		return InSource == ETileMutationSource::WorldGeneration || InSource == ETileMutationSource::PostProcess;
	}
}


bool UFarmSaveSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	// Only played worlds have a farm to save; the editor world regenerates its map from the seed.
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UFarmSaveSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	auto* Tiles = Collection.InitializeDependency<UTileWorldSubsystem>();
	auto* CropWorld = Collection.InitializeDependency<UCropSubsystem>();
	auto* DayCycle = Collection.InitializeDependency<UDayCycleSubsystem>();
	auto* RevertSystem = Collection.InitializeDependency<UFarmlandRevertSubsystem>();
	auto* ResourceWorld = Collection.InitializeDependency<UResourceSubsystem>();
	auto* PlaceableWorld = Collection.InitializeDependency<UPlaceableSubsystem>();
	auto* WearSystem = Collection.InitializeDependency<UPathWearSubsystem>();
	auto* WildWorld = Collection.InitializeDependency<UWildSubsystem>();
	if (Tiles && CropWorld) Bind(*Tiles, *CropWorld, DayCycle, RevertSystem, ResourceWorld, PlaceableWorld, WearSystem, WildWorld);
	SetVillages(Collection.InitializeDependency<UVillageSubsystem>());
}

void UFarmSaveSubsystem::Deinitialize()
{
	if (auto* Tiles = TileWorld.Get())
	{
		Tiles->OnTileChanged.RemoveAll(this);
		Tiles->OnWorldRebuilt.RemoveAll(this);
		Tiles->OnWorldCleared.RemoveAll(this);
	}
	if (auto* DayCycle = Days.Get()) DayCycle->OnDayStarted.RemoveAll(this);

	GeneratedTiles.Reset();
	Super::Deinitialize();
}

void UFarmSaveSubsystem::SetVillages(const UVillageSubsystem* InVillages)
{
	Villages = InVillages;
}

void UFarmSaveSubsystem::Bind(UTileWorldSubsystem& InTileWorld, UCropSubsystem& InCrops, UDayCycleSubsystem* InDays,
	UFarmlandRevertSubsystem* InRevert, UResourceSubsystem* InResources, UPlaceableSubsystem* InPlaceables, UPathWearSubsystem* InPathWear,
	UWildSubsystem* InWild)
{
	TileWorld = &InTileWorld;
	Crops = &InCrops;
	Days = InDays;
	Revert = InRevert;
	Resources = InResources;
	Placeables = InPlaceables;
	PathWear = InPathWear;
	Wild = InWild;

	InTileWorld.OnTileChanged.AddUObject(this, &UFarmSaveSubsystem::HandleTileChanged);
	InTileWorld.OnWorldRebuilt.AddUObject(this, &UFarmSaveSubsystem::HandleWorldRebuilt);
	InTileWorld.OnWorldCleared.AddUObject(this, &UFarmSaveSubsystem::HandleWorldCleared);
	if (InDays) InDays->OnDayStarted.AddUObject(this, &UFarmSaveSubsystem::HandleDayStarted);

	// Bound to a world that already has its map: treat that map as the generated one.
	if (InTileWorld.HasTiles()) HandleWorldRebuilt();
}

uint32 UFarmSaveSubsystem::HashTiles(TConstArrayView<FTileData> InTiles)
{
	// FTileData grows fields over time (it has a Water byte now that older saves did not have), so
	// the hash is built from the seven bytes a tile had before Water, per tile, in their declared
	// order. Hashing the whole struct would give a save from an older build a different hash.
	if (InTiles.IsEmpty()) return 0;

	TArray<uint8> Bytes;
	Bytes.Reserve(InTiles.Num() * 7);
	for (const FTileData& Tile : InTiles)
	{
		Bytes.Add(static_cast<uint8>(Tile.Type));
		Bytes.Add(static_cast<uint8>(Tile.Biome));
		Bytes.Add(Tile.Height);
		Bytes.Add(Tile.Slope);
		Bytes.Add(Tile.Fertility);
		Bytes.Add(Tile.Moisture);
		Bytes.Add(Tile.Flags);
	}
	return FCrc::MemCrc32(Bytes.GetData(), Bytes.Num());
}

int32 UFarmSaveSubsystem::NumChangedTiles() const
{
	const auto* Tiles = TileWorld.Get();
	if (!Tiles) return 0;

	int32 Count = 0;
	for (const auto& Pair : GeneratedTiles) if (Tiles->GetGrid().GetTile(Pair.Key) != Pair.Value) ++Count;
	return Count;
}

void UFarmSaveSubsystem::Capture(UFarmSaveGame& OutSave) const
{
	OutSave.Version = UFarmSaveGame::CurrentVersion;
	OutSave.MapHash = GeneratedMapHash;
	OutSave.GenerationVersion = TileGeneration::WorldVersion;
	OutSave.Home = KeptHome;
	OutSave.Tiles.Reset();
	OutSave.Crops.Reset();

	if (const auto* Tiles = TileWorld.Get())
	{
		const auto& Grid = Tiles->GetGrid();
		OutSave.MapSize = Grid.GetSize();
		for (const auto& Pair : GeneratedTiles)
		{
			const auto& Current = Grid.GetTile(Pair.Key);
			if (Current == Pair.Value) continue;

			auto& Saved = OutSave.Tiles.AddDefaulted_GetRef();
			Saved.Coordinates = Pair.Key;
			Saved.Tile = Current;
			Saved.Generated = Pair.Value;
		}
	}

	if (const auto* CropWorld = Crops.Get())
	{
		for (const auto& Pair : CropWorld->GetCrops())
		{
			if (!Pair.Value.Type) continue;

			auto& Saved = OutSave.Crops.AddDefaulted_GetRef();
			Saved.Coordinates = Pair.Key;
			Saved.Type = FSoftObjectPath(Pair.Value.Type.Get());
			Saved.State = Pair.Value.State;
		}
	}

	OutSave.Rotation.Reset();
	if (const auto* CropWorld = Crops.Get())
	{
		for (const auto& Pair : CropWorld->GetRotation())
		{
			auto& Saved = OutSave.Rotation.AddDefaulted_GetRef();
			Saved.Coordinates = Pair.Key;
			Saved.LastCrop = Pair.Value.LastCrop;
			Saved.Repeats = Pair.Value.Repeats;
		}
	}

	OutSave.Neglect.Reset();

	if (const auto* RevertSystem = Revert.Get())
	{
		for (const auto& Pair : RevertSystem->GetTracked())
		{
			auto& Saved = OutSave.Neglect.AddDefaulted_GetRef();
			Saved.Coordinates = Pair.Key;
			Saved.Stage = Pair.Value.Stage;
			Saved.Nights = Pair.Value.Nights;
		}
	}

	OutSave.Placeables.Reset();
	OutSave.PathWear.Reset();
	if (const auto* PlaceableWorld = Placeables.Get()) PlaceableWorld->CaptureTo(OutSave.Placeables);
	if (const auto* WearSystem = PathWear.Get()) WearSystem->CaptureTo(OutSave.PathWear);

	// The same state always gives the same save, whatever order the changes happened in.
	auto ByCoordinates = [](const auto& A, const auto& B)
	{
		return A.Coordinates.Y != B.Coordinates.Y ? A.Coordinates.Y < B.Coordinates.Y : A.Coordinates.X < B.Coordinates.X;
	};
	OutSave.Tiles.Sort(ByCoordinates);
	OutSave.Crops.Sort(ByCoordinates);
	OutSave.Rotation.Sort(ByCoordinates);
	OutSave.Neglect.Sort(ByCoordinates);
	OutSave.Placeables.Sort(ByCoordinates);
	OutSave.PathWear.Sort(ByCoordinates);

	if (const auto* Shipping = GetWorld() ? GetWorld()->GetSubsystem<UShippingSubsystem>() : nullptr)
	{
		FarmSave::SaveItems(Shipping->GetBin(), OutSave.ShippingBin);
		FarmSave::SaveItems(Shipping->GetRecentlySold(), OutSave.RecentlySold);
		OutSave.ShippingStreak = Shipping->GetStreak();
	}

	if (const auto* Animals = GetWorld() ? GetWorld()->GetSubsystem<UAnimalSubsystem>() : nullptr) OutSave.Yard = Animals->GetYard();
	if (const auto* Village = GetWorld() ? GetWorld()->GetSubsystem<UVillageLifeSubsystem>() : nullptr) OutSave.Village = Village->GetLife();
	if (const auto* Bridges = GetWorld() ? GetWorld()->GetSubsystem<UBridgeSubsystem>() : nullptr) OutSave.RepairedBridges = Bridges->GetRepaired();
	if (const auto* Mine = GetWorld() ? GetWorld()->GetSubsystem<UMineSubsystem>() : nullptr) OutSave.Mine = Mine->GetSaved();
	if (const auto* Market = GetWorld() ? GetWorld()->GetSubsystem<UMarketSubsystem>() : nullptr) OutSave.Market = Market->GetMarket();
	if (const auto* Places = GetWorld() ? GetWorld()->GetSubsystem<UStationPlaces>() : nullptr) OutSave.Stations = Places->GetAll();
	OutSave.Wild = FSavedWild();
	if (const auto* WildWorld = Wild.Get()) WildWorld->CaptureTo(OutSave.Wild);

	const auto* DayCycle = Days.Get();
	if (!DayCycle) return;

	OutSave.Day = DayCycle->GetDay();
	OutSave.SecondsIntoDay = DayCycle->GetSecondsIntoDay();
}

bool UFarmSaveSubsystem::Apply(const UFarmSaveGame& InSave, FString* OutError, FFarmLoadReport* OutReport)
{
	auto Fail = [OutError](const FString& InReason)
	{
		if (OutError) *OutError = InReason;
		return false;
	};

	auto* Tiles = TileWorld.Get();
	auto* CropWorld = Crops.Get();
	if (!Tiles || !CropWorld || !Tiles->HasTiles()) return Fail(TEXT("There is no map to load onto"));
	if (InSave.Version > UFarmSaveGame::CurrentVersion)
	{
		return Fail(FString::Printf(TEXT("The save is version %d, this game reads up to %d"), InSave.Version, UFarmSaveGame::CurrentVersion));
	}

	const auto& Grid = Tiles->GetGrid();
	const auto bSameMap = InSave.MapHash == GeneratedMapHash;
	if (InSave.MapSize != Grid.GetSize() || (!bSameMap && InSave.WorldSeed != FindWorldSeed()))
	{
		return Fail(FString::Printf(TEXT("The save was made on another map (seed %d, %d x %d): the seed or the size changed"),
			InSave.WorldSeed, InSave.MapSize.X, InSave.MapSize.Y));
	}
	if (!bSameMap && InSave.GenerationVersion > TileGeneration::WorldVersion)
	{
		return Fail(FString::Printf(TEXT("The save's map was made by generator version %d, this game has %d"),
			InSave.GenerationVersion, TileGeneration::WorldVersion));
	}

	FFarmLoadReport Report;
	Report.bMigrated = !bSameMap;

	// Crops first: the save says which crops stand, and none of today's may survive the load.
	CropWorld->RemoveAll();

	FTileChangeContext Context;
	Context.Source = ETileMutationSource::SaveGame;
	Context.Step = FarmSavePrivate::LoadStep;
	Context.Instigator = this;

	// The placed things too, so that what is Occupied below is only stations and resources.
	if (auto* PlaceableWorld = Placeables.Get()) PlaceableWorld->RemoveAll(Context);

	// The buildings follow from the seed and the code that lays them out, so one may stand where an older save
	// has a field. The building stays, and the field is dropped like one that is under water now.
	const auto* VillageWorld = Villages.Get();
	const auto IsUnderBuilding = [VillageWorld](const FIntPoint& InTile) { return VillageWorld && VillageWorld->FindBuilding(InTile); };

	// Every tile ends up either as the save has it or as generation made it. One batch, so the visuals
	// redraw each chunk once.
	TMap<FIntPoint, FTileData> Targets;
	for (const auto& Pair : GeneratedTiles) Targets.Add(Pair.Key, Pair.Value);
	if (bSameMap)
	{
		for (const auto& Saved : InSave.Tiles)
		{
			if (IsUnderBuilding(Saved.Coordinates)) ++Report.TilesDropped;
			else if (Grid.Contains(Saved.Coordinates)) Targets.Add(Saved.Coordinates, Saved.Tile);
		}
	}
	else
	{
		// The saved Occupied flags belong to stations of the old map. The ones standing now (a load in the
		// middle of play) keep their tiles, and no field goes under them.
		TSet<FIntPoint> Stations;
		for (const auto& Pair : GeneratedTiles)
		{
			const auto& Current = Grid.GetTile(Pair.Key);
			if (!Current.HasFlag(ETileFlags::Occupied) || Pair.Value.HasFlag(ETileFlags::Occupied)) continue;
			Stations.Add(Pair.Key);
			Targets.Add(Pair.Key, Current);
		}

		for (const auto& Saved : InSave.Tiles)
		{
			if (!Grid.Contains(Saved.Coordinates) || Stations.Contains(Saved.Coordinates) || IsUnderBuilding(Saved.Coordinates))
			{
				if (FarmSaveMigration::HasWork(Saved)) ++Report.TilesDropped;
				continue;
			}

			// A tile nothing has changed yet still has its generated value.
			const auto* Remembered = GeneratedTiles.Find(Saved.Coordinates);
			const auto& Generated = Remembered ? *Remembered : Grid.GetTile(Saved.Coordinates);
			FTileData Carried;
			switch (FarmSaveMigration::CarryTile(Saved, Generated, Carried))
			{
				case ETileCarry::Kept:    ++Report.TilesKept;    break;
				case ETileCarry::Redone:  ++Report.TilesRedone;  break;
				case ETileCarry::Dropped: ++Report.TilesDropped; break;
				default: break;
			}
			Targets.Add(Saved.Coordinates, Carried);
		}
	}

	TArray<TPair<FIntPoint, FTileMutation>> Edits;
	Edits.Reserve(Targets.Num());
	for (const auto& Target : Targets) Edits.Emplace(Target.Key, FTileMutation().SetAll(Target.Value));

	Tiles->MutateTiles(Edits, Context);

	// A tree cleared since this save was made stands again.
	if (auto* ResourceWorld = Resources.Get())
	{
		for (const auto& Target : Targets) if (Target.Value.HasFlag(ETileFlags::Occupied)) ResourceWorld->RestoreGenerated(Target.Key);
	}
	if (auto* PlaceableWorld = Placeables.Get())
	{
		Report.ThingsReturned = PlaceableWorld->Restore(InSave.Placeables, bSameMap, IsUnderBuilding, Context, Report.ReturnedSeeds);
	}
	if (auto* WearSystem = PathWear.Get()) WearSystem->Restore(InSave.PathWear);
	// Also on a changed map: it leaves out what has no tree or no ground there now.
	if (auto* WildWorld = Wild.Get()) WildWorld->Restore(InSave.Wild, InSave.Day);

	// The save replaces the neglect counts; a save without them starts every count at zero. A
	// refused save never gets here, so its counts are left as they are.
	if (auto* RevertSystem = Revert.Get())
	{
		TMap<FIntPoint, FarmlandRevert::FNeglectedTile> Tracked;
		for (const auto& Saved : InSave.Neglect) Tracked.Add(Saved.Coordinates, { Saved.Stage, Saved.Nights });
		RevertSystem->SetTracked(Tracked);
	}

	RestoreCrops(InSave, [&](const FSavedCrop& InCrop, const UCropType& InType)
	{
		if (bSameMap && !IsUnderBuilding(InCrop.Coordinates)) return;

		// Its field could not be carried over: the player gets the seed back.
		Report.ReturnedSeeds.Add(EItemKind::Seed, &InType, 1);
		++Report.CropsReturned;
	});
	for (const auto& Saved : InSave.Rotation) CropWorld->RestoreRotation(Saved.Coordinates, { Saved.LastCrop, Saved.Repeats });

	if (auto* DayCycle = Days.Get()) DayCycle->RestoreTime(InSave.Day, InSave.SecondsIntoDay);

	if (auto* Shipping = GetWorld() ? GetWorld()->GetSubsystem<UShippingSubsystem>() : nullptr)
	{
		FFarmInventory Bin;
		FarmSave::LoadItems(InSave.ShippingBin, Bin);
		FFarmInventory RecentlySold;
		FarmSave::LoadItems(InSave.RecentlySold, RecentlySold);
		Shipping->Restore(Bin, RecentlySold, InSave.ShippingStreak);
	}

	// Also on a changed map: friends are not tied to a place.
	if (auto* Village = GetWorld() ? GetWorld()->GetSubsystem<UVillageLifeSubsystem>() : nullptr) Village->Restore(InSave.Village);
	// Before the player appears, who may have saved on one.
	if (auto* Bridges = GetWorld() ? GetWorld()->GetSubsystem<UBridgeSubsystem>() : nullptr) Bridges->Restore(InSave.RepairedBridges);
	if (auto* Mine = GetWorld() ? GetWorld()->GetSubsystem<UMineSubsystem>() : nullptr)
	{
		// Kept on a changed map too: the game mode checks the ground, as for every station.
		auto Saved = InSave.Mine;
		const auto Standing = Mine->GetSaved().Entrance;
		if (Standing != FIntPoint::NoneValue) Saved.Entrance = Standing;
		Mine->Restore(Saved);
	}
	if (auto* Market = GetWorld() ? GetWorld()->GetSubsystem<UMarketSubsystem>() : nullptr)
	{
		auto Saved = InSave.Market;
		if (!bSameMap) Saved.Tile = FIntPoint::NoneValue;
		Market->Restore(Saved);
	}
	auto* Places = GetWorld() ? GetWorld()->GetSubsystem<UStationPlaces>() : nullptr;
	if (Places) Places->Restore(InSave.Stations);

	if (auto* Animals = GetWorld() ? GetWorld()->GetSubsystem<UAnimalSubsystem>() : nullptr)
	{
		auto Yard = InSave.Yard;
		// The henhouse and barn that stand now (a load in the middle of play) stay where they are. At the start of play
		// the game mode builds them at the saved places, or finds others when the ground does not allow it any more.
		const auto& Standing = Animals->GetYard();
		if (Standing.HouseTile != FIntPoint::NoneValue) Yard.HouseTile = Standing.HouseTile;
		if (Standing.BarnTile != FIntPoint::NoneValue) Yard.BarnTile = Standing.BarnTile;
		Animals->Restore(Yard);
	}

	if (OutReport) *OutReport = Report;
	return true;
}

void UFarmSaveSubsystem::RestoreCrops(const UFarmSaveGame& InSave, TFunctionRef<void(const FSavedCrop&, const UCropType&)> InOnRefused)
{
	int32 MissingTypes = 0;
	for (const auto& Saved : InSave.Crops)
	{
		auto* Object = Saved.Type.ResolveObject();
		if (!Object) Object = Saved.Type.TryLoad();
		const auto* Type = Cast<UCropType>(Object);
		if (!Type)
		{
			++MissingTypes;
			continue;
		}
		if (!Crops->RestoreCrop(Saved.Coordinates, *Type, Saved.State)) InOnRefused(Saved, *Type);
	}
	if (MissingTypes > 0) UE_LOG(LogFarmSave, Warning, TEXT("%d saved crops were dropped: their crop asset no longer exists"), MissingTypes);
}

void UFarmSaveSubsystem::CaptureLand(const FVector& InPlayer, UFarmSaveGame& OutSave) const
{
	auto* World = GetWorld();
	const auto* ResourceWorld = Resources.Get();
	if (!World || !ResourceWorld) return;

	const auto Start = FPlatformTime::Seconds();
	const auto& Grid = TileWorld->GetGrid();
	const auto Window = SavedLand::GetWindow(Grid.GetSize(), Grid.GetLayout().WorldToTile(InPlayer));
	auto& Land = OutSave.Land;
	SavedLand::Pack(Grid, ResourceWorld->GetResources(), Window, Land);
	if (Land.IsEmpty()) return;

	for (TActorIterator<AFarmStation> It(World); It; ++It)
	{
		// The village puts up its own.
		if (Cast<AVillage>(It->GetOwner()) || !Land.Contains(Grid.GetLayout().WorldToTile(It->GetActorLocation()))) continue;
		const auto Kind = It->GetKind();
		// A bridge puts up its own signs.
		if (Kind == EFarmStationKind::Bridge) continue;
		// Down in the mine, under the land.
		if (Kind == EFarmStationKind::MineLadder || Kind == EFarmStationKind::MineRock || Kind == EFarmStationKind::MineClay) continue;
		Land.Stations.Add({ Kind, It->GetActorTransform() });
	}

	if (const auto* BridgeWorld = World->GetSubsystem<UBridgeSubsystem>())
	{
		const auto& Sites = BridgeWorld->GetBridges();
		for (int32 Index = 0; Index < Sites.Num(); ++Index)
		{
			const auto& Site = Sites[Index];
			const auto bCut = Site.GetBankTiles().ContainsByPredicate([&Land](const FIntPoint& InTile) { return !Land.Contains(InTile); });
			if (!bCut) Land.Bridges.Add({ Site.First, Site.Along, Site.Length, BridgeWorld->IsRepaired(Index) });
		}
	}

	const auto* VillageWorld = Villages.Get();
	if (VillageWorld)
	{
		const auto& Plans = VillageWorld->GetVillages();
		for (int32 Index = 0; Index < Plans.Num(); ++Index)
		{
			const auto& Plan = Plans[Index];
			const auto bInside = Land.Contains(Plan.Centre) && !Plan.Buildings.ContainsByPredicate([&Land](const FVillageBuilding& InBuilding)
			{
				return !Land.Contains(InBuilding.NW) || !Land.Contains(InBuilding.GetMax());
			});
			// One cut by the edge is too far away to see.
			if (!bInside) continue;

			auto& Saved = Land.Villages.AddDefaulted_GetRef();
			Saved.Centre = Plan.Centre;
			Saved.bHome = Index == 0;
			for (const auto& Building : Plan.Buildings) Saved.Buildings.Add({ Building.Kind, Building.NW, Building.Size, Building.Facing });
		}
	}
	UE_LOG(LogFarmSave, Log, TEXT("Saved the land around the player for the menu: %d x %d tiles, %.0f KB, %.1f ms"),
		Window.Width(), Window.Height(), Land.Data.Num() / 1024.0, (FPlatformTime::Seconds() - Start) * 1000.0);
}

bool UFarmSaveSubsystem::ShowLand(const UFarmSaveGame& InSave)
{
	auto* Tiles = TileWorld.Get();
	auto* ResourceWorld = Resources.Get();
	if (!ensure(bReadOnly) || !Tiles || !ResourceWorld || !Crops.IsValid()) return false;

	FTileGrid Grid;
	TArray<FTileResource> Standing;
	const auto& Land = InSave.Land;
	if (!SavedLand::Unpack(Land, Grid, Standing)) return false;

	// Before the map, so nothing sees it at another time or in other weather.
	auto* World = GetWorld();
	if (auto* DayCycle = Days.Get())
	{
		DayCycle->SetStopped(true);
		DayCycle->RestoreTime(InSave.Day, InSave.SecondsIntoDay);
	}
	if (auto* Weather = World ? World->GetSubsystem<UWeatherSubsystem>() : nullptr) Weather->SetSeed(InSave.WorldSeed);

	Tiles->SetGrid(MoveTemp(Grid));
	ResourceWorld->SetGeneratedResources(Standing);

	FTileChangeContext Context;
	Context.Source = ETileMutationSource::SaveGame;
	Context.Step = FarmSavePrivate::LoadStep;
	Context.Instigator = this;
	const auto IsInside = [&Land](const auto& InSaved) { return Land.Contains(InSaved.Coordinates); };
	if (auto* PlaceableWorld = Placeables.Get())
	{
		FFarmInventory Ignored;
		PlaceableWorld->Restore(InSave.Placeables.FilterByPredicate(IsInside), true, [](const FIntPoint&) { return false; }, Context, Ignored);
	}
	if (auto* WearSystem = PathWear.Get()) WearSystem->Restore(InSave.PathWear.FilterByPredicate(IsInside));
	if (auto* WildWorld = Wild.Get())
	{
		// The trees are already in the land as big as they were.
		FSavedWild SavedWild;
		SavedWild.Picked = InSave.Wild.Picked.FilterByPredicate(IsInside);
		SavedWild.Forage = InSave.Wild.Forage.FilterByPredicate(IsInside);
		WildWorld->Restore(SavedWild, InSave.Day);
	}
	if (auto* RevertSystem = Revert.Get())
	{
		TMap<FIntPoint, FarmlandRevert::FNeglectedTile> Tracked;
		for (const auto& Saved : InSave.Neglect) if (IsInside(Saved)) Tracked.Add(Saved.Coordinates, { Saved.Stage, Saved.Nights });
		RevertSystem->SetTracked(Tracked);
	}
	RestoreCrops(InSave, [](const FSavedCrop&, const UCropType&) {});
	if (auto* Animals = World ? World->GetSubsystem<UAnimalSubsystem>() : nullptr) Animals->Restore(InSave.Yard);
	return true;
}

bool UFarmSaveSubsystem::SaveToSlot(const FString& InSlot)
{
	if (bReadOnly)
	{
		UE_LOG(LogFarmSave, Warning, TEXT("Did not save '%s': this world only shows a farm"), *InSlot);
		return false;
	}
	if (InSlot == DefaultSlot) ForgetStartSave();

	const auto* Tiles = TileWorld.Get();
	if (!Tiles || !Tiles->HasTiles())
	{
		UE_LOG(LogFarmSave, Warning, TEXT("Nothing to save: there is no map"));
		return false;
	}

	auto* Save = NewObject<UFarmSaveGame>();
	Capture(*Save);
	Save->WorldSeed = FindWorldSeed();

	const auto* Controller = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (const APawn* Pawn = Controller ? Controller->GetPawn() : nullptr)
	{
		Save->bHasPlayer = true;
		const auto* Mine = GetWorld()->GetSubsystem<UMineSubsystem>();
		Save->PlayerTransform = Mine ? Mine->GetSurfaceTransform(*Pawn) : Pawn->GetActorTransform();
		CaptureLand(Save->PlayerTransform.GetLocation(), *Save);
	}
	if (const auto* Farmer = Controller ? Controller->FindComponentByClass<UFarmerComponent>() : nullptr)
	{
		Save->bHasFarmer = true;
		Farmer->CaptureTo(Save->Farmer);
	}

	if (!KeepReplacedFarm(InSlot)) return false;
	if (!UGameplayStatics::SaveGameToSlot(Save, InSlot, 0))
	{
		UE_LOG(LogFarmSave, Error, TEXT("Could not write save slot '%s'"), *InSlot);
		return false;
	}

	OwnSlots.Add(InSlot);
	UE_LOG(LogFarmSave, Log, TEXT("Saved '%s': day %d, %d changed tiles, %d crops"), *InSlot, Save->Day, Save->Tiles.Num(), Save->Crops.Num());
	return true;
}

bool UFarmSaveSubsystem::LoadFromSlot(const FString& InSlot)
{
	TArray<uint8> File;
	auto* Save = ReadSlot(InSlot, &File);
	if (!Save) return false;

	FString Error;
	FFarmLoadReport Report;
	if (!Apply(*Save, &Error, &Report))
	{
		UE_LOG(LogFarmSave, Warning, TEXT("Did not load '%s': %s"), *InSlot, *Error);
		return false;
	}

	auto* Controller = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	const auto Place = FindPlayerPlace(*Save, Report.bMigrated);
	if (Pawn && Place.IsSet())
	{
		Controller->StopMovement();
		Pawn->SetActorTransform(Place.GetValue(), false, nullptr, ETeleportType::TeleportPhysics);
	}
	ApplyFarmer(*Save, Report.ReturnedSeeds);
	FinishLoad(*Save, InSlot, File, Report);
	return true;
}

bool UFarmSaveSubsystem::DeleteSlot(const FString& InSlot)
{
	if (!UGameplayStatics::DoesSaveGameExist(InSlot, 0))
	{
		UE_LOG(LogFarmSave, Log, TEXT("No save slot '%s' to delete"), *InSlot);
		return false;
	}

	if (InSlot == DefaultSlot) ForgetStartSave();
	const auto bDeleted = UGameplayStatics::DeleteGameInSlot(InSlot, 0);
	UE_LOG(LogFarmSave, Log, TEXT("%s save slot '%s'"), bDeleted ? TEXT("Deleted") : TEXT("Could not delete"), *InSlot);
	return bDeleted;
}

bool UFarmSaveSubsystem::LoadOnStart(FTransform& OutPlayerTransform)
{
	if (!FarmSavePrivate::CVarLoadOnStart.GetValueOnGameThread() || !UGameplayStatics::DoesSaveGameExist(DefaultSlot, 0)) return false;

	const auto* Save = ReadStartSave();
	if (!Save) return false;

	// A load is the last thing the read was kept for.
	const auto File = MoveTemp(StartFile);
	const TStrongObjectPtr<const UFarmSaveGame> Held(Save);
	ForgetStartSave();

	FString Error;
	FFarmLoadReport Report;
	if (!Apply(*Save, &Error, &Report))
	{
		UE_LOG(LogFarmSave, Warning, TEXT("Starting a new farm, the save '%s' was not loaded: %s. CFG.Save.Delete removes it."), *DefaultSlot, *Error);
		return false;
	}

	ApplyFarmer(*Save, Report.ReturnedSeeds);
	FinishLoad(*Save, DefaultSlot, File, Report);

	const auto Place = FindPlayerPlace(*Save, Report.bMigrated);
	if (!Place.IsSet()) return false;
	OutPlayerTransform = Place.GetValue();
	return true;
}

TOptional<FTransform> UFarmSaveSubsystem::FindPlayerPlace(const UFarmSaveGame& InSave, bool bInMigrated) const
{
	if (!InSave.bHasPlayer) return {};
	if (!bInMigrated) return InSave.PlayerTransform;

	const auto* Tiles = TileWorld.Get();
	FIntPoint Coordinates;
	const auto* Tile = Tiles ? Tiles->FindTileAt(InSave.PlayerTransform.GetLocation(), &Coordinates) : nullptr;
	if (!Tile || !TileReachability::IsWalkable(*Tile) || Tile->HasFlag(ETileFlags::Occupied)) return {};
	const auto* VillageWorld = Villages.Get();
	if (VillageWorld && VillageWorld->FindBuilding(Coordinates)) return {};

	// The middle of the tile, on its top, as the game mode does at home: the ground may be higher than it was, and a
	// neighbour that rose would block the edge.
	constexpr double StandClearance = 2.0;
	const auto* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode() : nullptr;
	const auto* PawnClass = GameMode ? GameMode->DefaultPawnClass.Get() : nullptr;
	auto Location = Tiles->GetLayout().TileCenter(Coordinates, TileData::GetTopLevel(*Tile));
	Location.Z += StandClearance + (PawnClass ? PawnClass->GetDefaultObject<APawn>()->GetDefaultHalfHeight() : 0.f);

	auto Place = InSave.PlayerTransform;
	Place.SetLocation(Location);
	return Place;
}

void UFarmSaveSubsystem::FinishLoad(const UFarmSaveGame& InSave, const FString& InSlot, const TArray<uint8>& InFile,
	const FFarmLoadReport& InReport)
{
	OwnSlots = { InSlot };
	UE_LOG(LogFarmSave, Log, TEXT("Loaded '%s': day %d, %d changed tiles, %d crops"), *InSlot, InSave.Day, InSave.Tiles.Num(), InSave.Crops.Num());
	if (!InReport.bMigrated) return;

	UE_LOG(LogFarmSave, Warning,
		TEXT("Generation changed since '%s' was saved (version %d, now %d). Tiles: %d kept, %d redone on new ground, %d dropped. %d crops came back as seeds, %d placed things as items."),
		*InSlot, InSave.GenerationVersion, TileGeneration::WorldVersion,
		InReport.TilesKept, InReport.TilesRedone, InReport.TilesDropped, InReport.CropsReturned, InReport.ThingsReturned);

	// Loading a kept slot again must not make a copy of the copy.
	const auto Suffix = FString::Printf(TEXT("_Gen%d_%08x"), InSave.GenerationVersion, InSave.MapHash);
	if (InSlot.EndsWith(Suffix)) return;

	const auto Backup = InSlot + Suffix;
	// The file itself, not the loaded object saved again: that need not come out as the same bytes.
	if (UGameplayStatics::SaveDataToSlot(InFile, Backup, 0))
	{
		UE_LOG(LogFarmSave, Warning, TEXT("The save as it was is kept in slot '%s'"), *Backup);
	}
	else
	{
		UE_LOG(LogFarmSave, Error, TEXT("Could not keep a copy of '%s' in slot '%s'; the next save replaces it"), *InSlot, *Backup);
	}
}

FString UFarmSaveSubsystem::GetReplacedSlot(const FString& InSlot, TConstArrayView<uint8> InFile)
{
	return FString::Printf(TEXT("%s_Old_%08x"), *InSlot, FCrc::MemCrc32(InFile.GetData(), InFile.Num()));
}

bool UFarmSaveSubsystem::KeepReplacedFarm(const FString& InSlot) const
{
	if (OwnSlots.Contains(InSlot) || !UGameplayStatics::DoesSaveGameExist(InSlot, 0)) return true;

	// The bytes, unread: a file this build cannot load is worth keeping too.
	TArray<uint8> File;
	if (UGameplayStatics::LoadDataFromSlot(File, InSlot, 0))
	{
		const auto Kept = GetReplacedSlot(InSlot, File);
		if (UGameplayStatics::SaveDataToSlot(File, Kept, 0))
		{
			UE_LOG(LogFarmSave, Warning, TEXT("'%s' held another farm, which is kept in slot '%s'"), *InSlot, *Kept);
			return true;
		}
	}

	UE_LOG(LogFarmSave, Error, TEXT("Did not save '%s': it holds another farm, and that could not be copied"), *InSlot);
	return false;
}

void UFarmSaveSubsystem::ApplyFarmer(const UFarmSaveGame& InSave, const FFarmInventory& InReturnedSeeds) const
{
	// A save from before the inventory existed leaves the farmer with what they have.
	if (!InSave.bHasFarmer) return;

	const auto* Controller = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	auto* Farmer = Controller ? Controller->FindComponentByClass<UFarmerComponent>() : nullptr;
	if (!Farmer) return;

	TArray<FSavedItemStack> Seeds;
	FarmSave::SaveItems(InReturnedSeeds, Seeds);
	auto Saved = InSave.Farmer;
	Saved.Items.Append(Seeds);

	const int32 Dropped = Farmer->RestoreFrom(Saved);
	if (Dropped > 0) UE_LOG(LogFarmSave, Warning, TEXT("%d saved item stacks were dropped: their crop or item type no longer exists"), Dropped);
}

FFarmHome UFarmSaveSubsystem::PickKeptHome(const UFarmSaveGame& InSave, int32 InSeed, FIntPoint InMapSize,
	const FFarmHome& InLevelHome)
{
	// What Apply refuses must not shape the map of the new farm that starts instead.
	if (InSave.Version > UFarmSaveGame::CurrentVersion || InSave.GenerationVersion > TileGeneration::WorldVersion
		|| InSave.WorldSeed != InSeed || InSave.MapSize != InMapSize) return FFarmHome();

	if (InSave.Home.IsSet()) return InSave.Home;
	if (InSave.GenerationVersion >= TileGeneration::RegionalFarmVersion) return FFarmHome();

	auto Home = InLevelHome;
	for (const auto& Saved : InSave.Tiles) if (Saved.Tile.Type == ETileType::Farmland) Home.Fields.Add(Saved.Coordinates);
	return Home;
}

FFarmHome UFarmSaveSubsystem::FindKeptHome(int32 InSeed, FIntPoint InMapSize, const FFarmHome& InLevelHome, const FString& InSlot)
{
	if (!FarmSavePrivate::CVarLoadOnStart.GetValueOnGameThread() || !UGameplayStatics::DoesSaveGameExist(InSlot, 0)) return FFarmHome();

	const auto* Save = InSlot == DefaultSlot ? ReadStartSave() : ReadSlot(InSlot);
	return Save ? PickKeptHome(*Save, InSeed, InMapSize, InLevelHome) : FFarmHome();
}

UFarmSaveGame* UFarmSaveSubsystem::ReadStartSave()
{
	if (!StartSave) StartSave = ReadSlot(DefaultSlot, &StartFile);
	return StartSave;
}

void UFarmSaveSubsystem::ForgetStartSave()
{
	StartSave = nullptr;
	StartFile.Empty();
}

UFarmSaveGame* UFarmSaveSubsystem::ReadSlot(const FString& InSlot, TArray<uint8>* OutFile) const
{
	if (!UGameplayStatics::DoesSaveGameExist(InSlot, 0))
	{
		UE_LOG(LogFarmSave, Warning, TEXT("No save slot '%s'"), *InSlot);
		return nullptr;
	}

	TArray<uint8> File;
	auto* Save = UGameplayStatics::LoadDataFromSlot(File, InSlot, 0)
		? Cast<UFarmSaveGame>(UGameplayStatics::LoadGameFromMemory(File)) : nullptr;
	if (OutFile) *OutFile = MoveTemp(File);
	if (!Save) UE_LOG(LogFarmSave, Error, TEXT("Save slot '%s' could not be read or is not a farm save"), *InSlot);
	return Save;
}

int32 UFarmSaveSubsystem::FindWorldSeed() const
{
	auto* World = GetWorld();
	if (!World) return 0;

	TActorIterator<ATileWorldGenerator> It(World);
	return It ? It->GetWorldSeed() : 0;
}

void UFarmSaveSubsystem::HandleTileChanged(const FTileChange& InChange)
{
	// Generation is reproduced from the seed; everything else is what a save has to carry.
	if (FarmSavePrivate::IsGenerationSource(InChange.Context.Source)) return;

	// The first change of a tile tells its generated value; later ones do not.
	if (!GeneratedTiles.Contains(InChange.Coordinates)) GeneratedTiles.Add(InChange.Coordinates, InChange.Before);
}

void UFarmSaveSubsystem::HandleWorldRebuilt()
{
	OwnSlots.Reset();
	GeneratedTiles.Reset();
	const auto* Tiles = TileWorld.Get();
	GeneratedMapHash = Tiles ? HashTiles(Tiles->GetGrid().GetTiles()) : 0;
}

void UFarmSaveSubsystem::HandleWorldCleared()
{
	OwnSlots.Reset();
	KeptHome = FFarmHome();
	GeneratedTiles.Reset();
	GeneratedMapHash = 0;
}

void UFarmSaveSubsystem::HandleDayStarted(int32 InDay)
{
	// Like going to bed in a farming game: the morning is saved. Only in a played world, never in tests.
	const auto* World = GetWorld();
	if (World && World->IsGameWorld() && FarmSavePrivate::CVarAutosave.GetValueOnGameThread()) SaveToSlot(DefaultSlot);
}
