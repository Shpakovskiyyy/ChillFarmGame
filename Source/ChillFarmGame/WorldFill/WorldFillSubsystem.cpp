#include "WorldFillSubsystem.h"

#include "ResourceSubsystem.h"
#include "TileWorldSubsystem.h"
#include "WorldFillActor.h"
#include "WorldFillSettings.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "TileMutation.h"
#include "Grid/PCGPartitionActor.h"
#include "PCGWorldActor.h"
#include "Subsystems/PCGSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogWorldFillSubsystem, Log, All);

// Smoothed frame time kept by the engine (UnrealEngine.cpp); exported but not declared in a public header.
extern ENGINE_API float GAverageFPS;
extern ENGINE_API float GAverageMS;


namespace WorldFillSubsystemPrivate
{
	FAutoConsoleCommandWithWorld ReportCommand(
		TEXT("CFG.WorldFill.Report"),
		TEXT("Logs how the world fill draws: generated PCG cells, instanced components and instances, per mesh."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* InWorld)
		{
			const auto* Fill = InWorld ? InWorld->GetSubsystem<UWorldFillSubsystem>() : nullptr;
			if (!Fill) return;
			Fill->LogReport();
			// Also as a file, for runs without a console (see -CFGExecAfter in ChillFarmGame.cpp).
			FFileHelper::SaveStringToFile(Fill->MakeReport(), *FPaths::Combine(FPaths::ProjectLogDir(), TEXT("WorldFillReport.txt")));
		}));

	FAutoConsoleCommandWithWorldAndArgs ClearAroundCommand(
		TEXT("CFG.WorldFill.ClearAround"),
		TEXT("Removes the resources within N tiles (default 5) of the player, as gameplay would. For checking that cells regenerate."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& InArgs, UWorld* InWorld)
		{
			auto* Resources = InWorld ? InWorld->GetSubsystem<UResourceSubsystem>() : nullptr;
			const UTileWorldSubsystem* Tiles = Resources ? Resources->GetTileWorld() : nullptr;
			const APlayerController* Player = InWorld ? InWorld->GetFirstPlayerController() : nullptr;
			const APawn* Pawn = Player ? Player->GetPawn() : nullptr;
			if (!Tiles || !Tiles->HasTiles() || !Pawn) return;

			const int32 Radius = InArgs.IsEmpty() ? 5 : FMath::Max(0, FCString::Atoi(*InArgs[0]));
			const FIntPoint Centre = Tiles->GetLayout().WorldToTile(Pawn->GetActorLocation());
			FTileChangeContext Context;
			Context.Source = ETileMutationSource::Gameplay;
			Context.Step = TEXT("ClearAround");
			int32 Removed = 0;
			for (int32 Y = Centre.Y - Radius; Y <= Centre.Y + Radius; ++Y)
			{
				for (int32 X = Centre.X - Radius; X <= Centre.X + Radius; ++X)
				{
					Removed += Resources->RemoveResource(FIntPoint(X, Y), Context) ? 1 : 0;
				}
			}
			UE_LOG(LogWorldFillSubsystem, Display, TEXT("Removed %d resources within %d tiles of %d, %d."), Removed, Radius, Centre.X, Centre.Y);
		}));

	// Runtime generation needs a PCG world actor. A level without one gets a transient one, so the
	// level is not changed on disk (a saved one is used as it is).
	void EnsurePCGWorldActor(UWorld& InWorld, bool bInPreviewInEditor)
	{
		UPCGSubsystem* PCG = UPCGSubsystem::GetInstance(&InWorld);
		if (!PCG) return;

		APCGWorldActor* WorldActor = PCG->FindPCGWorldActor();
		if (!WorldActor)
		{
			FActorSpawnParameters Params;
			Params.ObjectFlags |= RF_Transient;
			Params.OverrideLevel = InWorld.PersistentLevel;
			WorldActor = InWorld.SpawnActor<APCGWorldActor>(Params);
			if (!WorldActor) return;
			// In a game world BeginPlay registers it too; registering twice keeps the first.
			PCG->RegisterPCGWorldActor(WorldActor);
		}
#if WITH_EDITORONLY_DATA
		WorldActor->bTreatEditorViewportAsGenerationSource = bInPreviewInEditor;
#endif
	}
}


void UWorldFillSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	if (UTileWorldSubsystem* Tiles = Collection.InitializeDependency<UTileWorldSubsystem>())
	{
		TileWorld = Tiles;
		Tiles->OnWorldRebuilt.AddUObject(this, &UWorldFillSubsystem::HandleWorldRebuilt);
		Tiles->OnWorldCleared.AddUObject(this, &UWorldFillSubsystem::HandleWorldCleared);
		Tiles->OnTilesChanged.AddUObject(this, &UWorldFillSubsystem::HandleTilesChanged);
	}
	if (UResourceSubsystem* ResourceWorld = Collection.InitializeDependency<UResourceSubsystem>())
	{
		Resources = ResourceWorld;
		ResourceWorld->OnResourcesChanged.AddUObject(this, &UWorldFillSubsystem::HandleResourcesChanged);
		ResourceWorld->OnResourcesReset.AddUObject(this, &UWorldFillSubsystem::HandleResourcesReset);
	}

}


void UWorldFillSubsystem::Deinitialize()
{
	if (UTileWorldSubsystem* Tiles = TileWorld.Get())
	{
		Tiles->OnWorldRebuilt.RemoveAll(this);
		Tiles->OnWorldCleared.RemoveAll(this);
		Tiles->OnTilesChanged.RemoveAll(this);
	}
	if (UResourceSubsystem* ResourceWorld = Resources.Get())
	{
		ResourceWorld->OnResourcesChanged.RemoveAll(this);
		ResourceWorld->OnResourcesReset.RemoveAll(this);
	}
	if (FillActor) FillActor->Destroy();
	FillActor = nullptr;
	DecorationKeys.Reset();
	Super::Deinitialize();
}

FResourceLook UWorldFillSubsystem::GetResourceLook(const UResourceTypeData& InType, uint8 InVariant)
{
	return ResourceLooks::Resolve(InType, InVariant, *this, PlaceholderMaterials);
}

uint32 UWorldFillSubsystem::DecorationKey(const FTileData& InTile)
{
	const uint32 Occupied = InTile.HasFlag(ETileFlags::Occupied) ? 1u : 0u;
	const uint32 Packed = static_cast<uint32>(InTile.Type) | (static_cast<uint32>(InTile.Biome) << 4) | (Occupied << 7)
		| (static_cast<uint32>(InTile.Height) << 8) | (static_cast<uint32>(InTile.Slope) << 16) | (static_cast<uint32>(InTile.Fertility) << 20);
	return HashCombineFast(Packed, static_cast<uint32>(InTile.Moisture));
}

bool UWorldFillSubsystem::CanDraw() const
{
	// Not in preview or inactive worlds, and never in tests (they have no world of their own).
	// Not GetWorld(): specs create the subsystem outside any world, where that would assert.
	const UWorld* World = Cast<UWorld>(GetOuter());
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE || World->WorldType == EWorldType::Editor);
}

void UWorldFillSubsystem::EnsureDrawer()
{
	UWorld* World = Cast<UWorld>(GetOuter());
	const UTileWorldSubsystem* Tiles = TileWorld.Get();
	if (!CanDraw() || !Tiles || !Tiles->HasTiles() || FillActor) return;

	const UWorldFillSettings* Settings = GetDefault<UWorldFillSettings>();
	WorldFillSubsystemPrivate::EnsurePCGWorldActor(*World, Settings->bPreviewInEditor);

	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	FillActor = World->SpawnActor<AWorldFillActor>(Params);
	if (FillActor) FillActor->Setup(*Settings);
}

void UWorldFillSubsystem::RebuildDecorationKeys()
{
	DecorationKeys.Reset();
	const UTileWorldSubsystem* Tiles = TileWorld.Get();
	if (!Tiles || !Tiles->HasTiles()) return;

	const TConstArrayView<FTileData> All = Tiles->GetGrid().GetTiles();
	DecorationKeys.SetNumUninitialized(All.Num());
	for (int32 Index = 0; Index < All.Num(); ++Index) DecorationKeys[Index] = DecorationKey(All[Index]);
}

void UWorldFillSubsystem::HandleWorldRebuilt()
{
	EnsureDrawer();
	RebuildDecorationKeys();
	if (FillActor) FillActor->FitToMap(TileWorld->GetLayout());
}

void UWorldFillSubsystem::HandleWorldCleared()
{
	DecorationKeys.Reset();
}

void UWorldFillSubsystem::HandleTilesChanged(TConstArrayView<FIntPoint> InTiles)
{
	const UTileWorldSubsystem* Tiles = TileWorld.Get();
	if (!FillActor || !Tiles || DecorationKeys.Num() != Tiles->GetLayout().NumTiles()) return;

	const FTileGridLayout& Layout = Tiles->GetLayout();
	TArray<FIntPoint> Changed;
	for (const FIntPoint& Tile : InTiles)
	{
		if (!Layout.Contains(Tile)) continue;
		const uint32 Key = DecorationKey(Tiles->GetGrid().GetTile(Tile));
		uint32& Known = DecorationKeys[Layout.ToIndex(Tile)];
		if (Key == Known) continue;
		Known = Key;
		Changed.Add(Tile);
	}
	FillActor->RefreshTiles(EWorldFillLayer::Decoration, Changed);
}

void UWorldFillSubsystem::HandleResourcesChanged(TConstArrayView<FIntPoint> InTiles)
{
	if (FillActor) FillActor->RefreshTiles(EWorldFillLayer::Resources, InTiles);
}

void UWorldFillSubsystem::HandleResourcesReset()
{
	EnsureDrawer();
	if (FillActor) FillActor->RefreshAll();
}

FString UWorldFillSubsystem::MakeReport() const
{
	const UWorld* World = Cast<UWorld>(GetOuter());
	if (!World) return FString();
	if (!FillActor)
	{
		return TEXT("World fill: no PCG fill actor, nothing drawn.");
	}

	int32 Cells = 0;
	int32 Components = 0;
	int64 Instances = 0;
	TMap<FString, int64> PerMesh;
	for (TActorIterator<APCGPartitionActor> It(World); It; ++It)
	{
		bool bHasInstances = false;
		It->ForEachComponent<UInstancedStaticMeshComponent>(false, [&](const UInstancedStaticMeshComponent* Component)
		{
			const int32 Count = Component->GetInstanceCount();
			if (Count == 0) return;
			bHasInstances = true;
			++Components;
			Instances += Count;
			PerMesh.FindOrAdd(Component->GetStaticMesh() ? Component->GetStaticMesh()->GetName() : TEXT("(none)")) += Count;
		});
		Cells += bHasInstances ? 1 : 0;
	}

	FString Report = FString::Printf(TEXT("World fill: %d partition actors with instances, %d instanced components, %lld instances. Frame %.2f ms (%.1f fps) on average.\n"),
		Cells, Components, Instances, GAverageMS, GAverageFPS);
	PerMesh.ValueSort([](int64 A, int64 B) { return A > B; });
	for (const TPair<FString, int64>& Pair : PerMesh)
	{
		Report += FString::Printf(TEXT("  %-28s %lld\n"), *Pair.Key, Pair.Value);
	}
	return Report;
}

void UWorldFillSubsystem::LogReport() const
{
	TArray<FString> Lines;
	MakeReport().ParseIntoArrayLines(Lines);
	for (const FString& Line : Lines) UE_LOG(LogWorldFillSubsystem, Display, TEXT("%s"), *Line);
}
