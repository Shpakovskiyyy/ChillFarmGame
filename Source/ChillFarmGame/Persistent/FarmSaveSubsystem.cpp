#include "FarmSaveSubsystem.h"

#include "CropSubsystem.h"
#include "CropType.h"
#include "DayCycleSubsystem.h"
#include "FarmerComponent.h"
#include "ShippingSubsystem.h"
#include "FarmSaveGame.h"
#include "TileWorldGenerator.h"
#include "TileWorldSubsystem.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Crc.h"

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
		TEXT("Load the default slot when play starts, if it exists and was made on this map."));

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

	UTileWorldSubsystem* Tiles = Collection.InitializeDependency<UTileWorldSubsystem>();
	UCropSubsystem* CropWorld = Collection.InitializeDependency<UCropSubsystem>();
	UDayCycleSubsystem* DayCycle = Collection.InitializeDependency<UDayCycleSubsystem>();
	if (Tiles && CropWorld) Bind(*Tiles, *CropWorld, DayCycle);
}

void UFarmSaveSubsystem::Deinitialize()
{
	if (UTileWorldSubsystem* Tiles = TileWorld.Get())
	{
		Tiles->OnTileChanged.RemoveAll(this);
		Tiles->OnWorldRebuilt.RemoveAll(this);
		Tiles->OnWorldCleared.RemoveAll(this);
	}
	if (UDayCycleSubsystem* DayCycle = Days.Get()) DayCycle->OnDayStarted.RemoveAll(this);

	GeneratedTiles.Reset();
	Super::Deinitialize();
}

void UFarmSaveSubsystem::Bind(UTileWorldSubsystem& InTileWorld, UCropSubsystem& InCrops, UDayCycleSubsystem* InDays)
{
	TileWorld = &InTileWorld;
	Crops = &InCrops;
	Days = InDays;

	InTileWorld.OnTileChanged.AddUObject(this, &UFarmSaveSubsystem::HandleTileChanged);
	InTileWorld.OnWorldRebuilt.AddUObject(this, &UFarmSaveSubsystem::HandleWorldRebuilt);
	InTileWorld.OnWorldCleared.AddUObject(this, &UFarmSaveSubsystem::HandleWorldCleared);
	if (InDays) InDays->OnDayStarted.AddUObject(this, &UFarmSaveSubsystem::HandleDayStarted);

	// Bound to a world that already has its map: treat that map as the generated one.
	if (InTileWorld.HasTiles()) HandleWorldRebuilt();
}

uint32 UFarmSaveSubsystem::HashTiles(TConstArrayView<FTileData> InTiles)
{
	// FTileData is seven single bytes with no padding (see the static_assert next to it), so the
	// array can be hashed as raw memory.
	return InTiles.IsEmpty() ? 0 : FCrc::MemCrc32(InTiles.GetData(), InTiles.Num() * sizeof(FTileData));
}

int32 UFarmSaveSubsystem::NumChangedTiles() const
{
	const UTileWorldSubsystem* Tiles = TileWorld.Get();
	if (!Tiles) return 0;

	int32 Count = 0;
	for (const TPair<FIntPoint, FTileData>& Pair : GeneratedTiles)
	{
		if (Tiles->GetGrid().GetTile(Pair.Key) != Pair.Value) ++Count;
	}
	return Count;
}

void UFarmSaveSubsystem::Capture(UFarmSaveGame& OutSave) const
{
	OutSave.Version = UFarmSaveGame::CurrentVersion;
	OutSave.MapHash = GeneratedMapHash;
	OutSave.Tiles.Reset();
	OutSave.Crops.Reset();

	if (const UTileWorldSubsystem* Tiles = TileWorld.Get())
	{
		const FTileGrid& Grid = Tiles->GetGrid();
		OutSave.MapSize = Grid.GetSize();
		for (const TPair<FIntPoint, FTileData>& Pair : GeneratedTiles)
		{
			const FTileData& Current = Grid.GetTile(Pair.Key);
			if (Current == Pair.Value) continue;

			FSavedTile& Saved = OutSave.Tiles.AddDefaulted_GetRef();
			Saved.Coordinates = Pair.Key;
			Saved.Tile = Current;
		}
	}

	if (const UCropSubsystem* CropWorld = Crops.Get())
	{
		for (const TPair<FIntPoint, FPlantedCrop>& Pair : CropWorld->GetCrops())
		{
			if (!Pair.Value.Type) continue;

			FSavedCrop& Saved = OutSave.Crops.AddDefaulted_GetRef();
			Saved.Coordinates = Pair.Key;
			Saved.Type = FSoftObjectPath(Pair.Value.Type.Get());
			Saved.State = Pair.Value.State;
		}
	}

	// The same state always gives the same save, whatever order the changes happened in.
	auto ByCoordinates = [](const auto& A, const auto& B)
	{
		return A.Coordinates.Y != B.Coordinates.Y ? A.Coordinates.Y < B.Coordinates.Y : A.Coordinates.X < B.Coordinates.X;
	};
	OutSave.Tiles.Sort(ByCoordinates);
	OutSave.Crops.Sort(ByCoordinates);

	if (const UShippingSubsystem* Shipping = GetWorld() ? GetWorld()->GetSubsystem<UShippingSubsystem>() : nullptr)
	{
		FarmSave::SaveItems(Shipping->GetBin(), OutSave.ShippingBin);
	}

	if (const UDayCycleSubsystem* DayCycle = Days.Get())
	{
		OutSave.Day = DayCycle->GetDay();
		OutSave.SecondsIntoDay = DayCycle->GetSecondsIntoDay();
	}
}

bool UFarmSaveSubsystem::Apply(const UFarmSaveGame& InSave, FString* OutError)
{
	auto Fail = [OutError](const FString& InReason)
	{
		if (OutError) *OutError = InReason;
		return false;
	};

	UTileWorldSubsystem* Tiles = TileWorld.Get();
	UCropSubsystem* CropWorld = Crops.Get();
	if (!Tiles || !CropWorld || !Tiles->HasTiles()) return Fail(TEXT("There is no map to load onto"));
	if (InSave.Version > UFarmSaveGame::CurrentVersion)
	{
		return Fail(FString::Printf(TEXT("The save is version %d, this game reads up to %d"), InSave.Version, UFarmSaveGame::CurrentVersion));
	}

	const FTileGrid& Grid = Tiles->GetGrid();
	if (InSave.MapSize != Grid.GetSize() || InSave.MapHash != GeneratedMapHash)
	{
		return Fail(FString::Printf(TEXT("The save was made on another map (seed %d, %d x %d): the seed, the size or the generation settings changed"),
			InSave.WorldSeed, InSave.MapSize.X, InSave.MapSize.Y));
	}

	// Crops first: the save says which crops stand, and none of today's may survive the load.
	CropWorld->RemoveAll();

	// Every tile ends up either as the save has it or as generation made it. One batch, so the visuals
	// redraw each chunk once.
	TMap<FIntPoint, FTileData> Targets;
	for (const TPair<FIntPoint, FTileData>& Pair : GeneratedTiles) Targets.Add(Pair.Key, Pair.Value);
	for (const FSavedTile& Saved : InSave.Tiles)
	{
		if (Grid.Contains(Saved.Coordinates)) Targets.Add(Saved.Coordinates, Saved.Tile);
	}

	TArray<TPair<FIntPoint, FTileMutation>> Edits;
	Edits.Reserve(Targets.Num());
	for (const TPair<FIntPoint, FTileData>& Target : Targets)
	{
		Edits.Emplace(Target.Key, FTileMutation().SetAll(Target.Value));
	}

	FTileChangeContext Context;
	Context.Source = ETileMutationSource::SaveGame;
	Context.Step = FarmSavePrivate::LoadStep;
	Context.Instigator = this;
	Tiles->MutateTiles(Edits, Context);

	int32 MissingTypes = 0;
	for (const FSavedCrop& Saved : InSave.Crops)
	{
		UObject* Object = Saved.Type.ResolveObject();
		if (!Object) Object = Saved.Type.TryLoad();
		const auto* Type = Cast<UCropType>(Object);
		if (!Type)
		{
			++MissingTypes;
			continue;
		}
		CropWorld->RestoreCrop(Saved.Coordinates, *Type, Saved.State);
	}
	if (MissingTypes > 0) UE_LOG(LogFarmSave, Warning, TEXT("%d saved crops were dropped: their crop asset no longer exists"), MissingTypes);

	if (UDayCycleSubsystem* DayCycle = Days.Get()) DayCycle->RestoreTime(InSave.Day, InSave.SecondsIntoDay);

	if (UShippingSubsystem* Shipping = GetWorld() ? GetWorld()->GetSubsystem<UShippingSubsystem>() : nullptr)
	{
		FFarmInventory Bin;
		FarmSave::LoadItems(InSave.ShippingBin, Bin);
		Shipping->Restore(Bin);
	}
	return true;
}

bool UFarmSaveSubsystem::SaveToSlot(const FString& InSlot)
{
	const UTileWorldSubsystem* Tiles = TileWorld.Get();
	if (!Tiles || !Tiles->HasTiles())
	{
		UE_LOG(LogFarmSave, Warning, TEXT("Nothing to save: there is no map"));
		return false;
	}

	auto* Save = NewObject<UFarmSaveGame>();
	Capture(*Save);
	Save->WorldSeed = FindWorldSeed();

	const APlayerController* Controller = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (const APawn* Pawn = Controller ? Controller->GetPawn() : nullptr)
	{
		Save->bHasPlayer = true;
		Save->PlayerTransform = Pawn->GetActorTransform();
	}
	if (const UFarmerComponent* Farmer = Controller ? Controller->FindComponentByClass<UFarmerComponent>() : nullptr)
	{
		Save->bHasFarmer = true;
		Farmer->CaptureTo(Save->Farmer);
	}

	if (!UGameplayStatics::SaveGameToSlot(Save, InSlot, 0))
	{
		UE_LOG(LogFarmSave, Error, TEXT("Could not write save slot '%s'"), *InSlot);
		return false;
	}

	UE_LOG(LogFarmSave, Log, TEXT("Saved '%s': day %d, %d changed tiles, %d crops"), *InSlot, Save->Day, Save->Tiles.Num(), Save->Crops.Num());
	return true;
}

bool UFarmSaveSubsystem::LoadFromSlot(const FString& InSlot)
{
	const UFarmSaveGame* Save = ReadSlot(InSlot);
	if (!Save) return false;

	FString Error;
	if (!Apply(*Save, &Error))
	{
		UE_LOG(LogFarmSave, Warning, TEXT("Did not load '%s': %s"), *InSlot, *Error);
		return false;
	}

	APlayerController* Controller = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	if (Pawn && Save->bHasPlayer)
	{
		Controller->StopMovement();
		Pawn->SetActorTransform(Save->PlayerTransform, false, nullptr, ETeleportType::TeleportPhysics);
	}
	ApplyFarmer(*Save);

	UE_LOG(LogFarmSave, Log, TEXT("Loaded '%s': day %d, %d changed tiles, %d crops"), *InSlot, Save->Day, Save->Tiles.Num(), Save->Crops.Num());
	return true;
}

bool UFarmSaveSubsystem::DeleteSlot(const FString& InSlot)
{
	if (!UGameplayStatics::DoesSaveGameExist(InSlot, 0))
	{
		UE_LOG(LogFarmSave, Log, TEXT("No save slot '%s' to delete"), *InSlot);
		return false;
	}

	const bool bDeleted = UGameplayStatics::DeleteGameInSlot(InSlot, 0);
	UE_LOG(LogFarmSave, Log, TEXT("%s save slot '%s'"), bDeleted ? TEXT("Deleted") : TEXT("Could not delete"), *InSlot);
	return bDeleted;
}

bool UFarmSaveSubsystem::LoadOnStart(FTransform& OutPlayerTransform)
{
	if (!FarmSavePrivate::CVarLoadOnStart.GetValueOnGameThread() || !UGameplayStatics::DoesSaveGameExist(DefaultSlot, 0)) return false;

	const UFarmSaveGame* Save = ReadSlot(DefaultSlot);
	if (!Save) return false;

	FString Error;
	if (!Apply(*Save, &Error))
	{
		UE_LOG(LogFarmSave, Warning, TEXT("Starting a new farm, the save '%s' was not loaded: %s. CFG.Save.Delete removes it."), *DefaultSlot, *Error);
		return false;
	}

	ApplyFarmer(*Save);
	UE_LOG(LogFarmSave, Log, TEXT("Loaded '%s': day %d, %d changed tiles, %d crops"), *DefaultSlot, Save->Day, Save->Tiles.Num(), Save->Crops.Num());
	if (Save->bHasPlayer) OutPlayerTransform = Save->PlayerTransform;
	return Save->bHasPlayer;
}

void UFarmSaveSubsystem::ApplyFarmer(const UFarmSaveGame& InSave) const
{
	// A save from before the inventory existed leaves the farmer with what they have.
	if (!InSave.bHasFarmer) return;

	const APlayerController* Controller = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	auto* Farmer = Controller ? Controller->FindComponentByClass<UFarmerComponent>() : nullptr;
	if (!Farmer) return;

	const int32 Dropped = Farmer->RestoreFrom(InSave.Farmer);
	if (Dropped > 0) UE_LOG(LogFarmSave, Warning, TEXT("%d saved item stacks were dropped: their crop asset no longer exists"), Dropped);
}

UFarmSaveGame* UFarmSaveSubsystem::ReadSlot(const FString& InSlot) const
{
	if (!UGameplayStatics::DoesSaveGameExist(InSlot, 0))
	{
		UE_LOG(LogFarmSave, Warning, TEXT("No save slot '%s'"), *InSlot);
		return nullptr;
	}

	auto* Save = Cast<UFarmSaveGame>(UGameplayStatics::LoadGameFromSlot(InSlot, 0));
	if (!Save) UE_LOG(LogFarmSave, Error, TEXT("Save slot '%s' could not be read or is not a farm save"), *InSlot);
	return Save;
}

int32 UFarmSaveSubsystem::FindWorldSeed() const
{
	UWorld* World = GetWorld();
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
	GeneratedTiles.Reset();
	const UTileWorldSubsystem* Tiles = TileWorld.Get();
	GeneratedMapHash = Tiles ? HashTiles(Tiles->GetGrid().GetTiles()) : 0;
}

void UFarmSaveSubsystem::HandleWorldCleared()
{
	GeneratedTiles.Reset();
	GeneratedMapHash = 0;
}

void UFarmSaveSubsystem::HandleDayStarted(int32 InDay)
{
	// Like going to bed in a farming game: the morning is saved. Only in a played world, never in tests.
	const UWorld* World = GetWorld();
	if (World && World->IsGameWorld() && FarmSavePrivate::CVarAutosave.GetValueOnGameThread()) SaveToSlot(DefaultSlot);
}
