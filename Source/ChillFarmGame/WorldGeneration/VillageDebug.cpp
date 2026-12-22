// Dev console commands for checking the villages in a running game without a hand on the mouse:
//   CFG.Village.Report         the clock, the money, and per village: its buildings, the road from the farm,
//                              the villagers and the stall
//   CFG.Village.GoToStall [N]  puts the farmer at the counter of village N's stall (0 is the first)
//   CFG.Village.GoToWell [N]   puts the farmer a few tiles from village N's well
//   CFG.Village.Buy            taps the nearest stall, through the same checks as the player's own tap
//   CFG.Village.SetTime D H    sets the day and the clock hour (6..26); no night runs

#include "ChillFarmGamePlayerController.h"
#include "CropType.h"
#include "DayCycleSubsystem.h"
#include "FarmCalendar.h"
#include "FarmStation.h"
#include "FarmerComponent.h"
#include "TerrainSettings.h"
#include "TileReachability.h"
#include "TileTerrain.h"
#include "TileWorldSubsystem.h"
#include "Village.h"

#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "HAL/IConsoleManager.h"

#if !UE_BUILD_SHIPPING

DEFINE_LOG_CATEGORY_STATIC(LogCFGVillageDebug, Log, All);

namespace VillageDebugPrivate
{
	TArray<AVillage*> FindVillages(UWorld* InWorld)
	{
		TArray<AVillage*> Villages;
		if (InWorld) for (TActorIterator<AVillage> It(InWorld); It; ++It) Villages.Add(*It);
		if (Villages.IsEmpty()) UE_LOG(LogCFGVillageDebug, Warning, TEXT("No villages in this world"));
		return Villages;
	}

	AVillage* FindVillage(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		const auto Villages = FindVillages(InWorld);
		const int32 Index = InArgs.IsEmpty() ? 0 : FCString::Atoi(*InArgs[0]);
		return Villages.IsValidIndex(Index) ? Villages[Index] : nullptr;
	}

	AChillFarmGamePlayerController* FindController(const UWorld* InWorld)
	{
		return InWorld ? Cast<AChillFarmGamePlayerController>(InWorld->GetFirstPlayerController()) : nullptr;
	}

	// Steps along road tiles from around the farm's bed to the tiles beside the well. INDEX_NONE without a way.
	int32 MeasureRoad(UWorld& InWorld, const FTileGrid& InGrid, const FIntPoint& InCentre)
	{
		constexpr int32 FarmRadiusTiles = 12;
		const AFarmStation* Bed = nullptr;
		for (TActorIterator<AFarmStation> It(&InWorld); It; ++It) if (It->GetKind() == EFarmStationKind::Bed) Bed = *It;
		if (!Bed) return INDEX_NONE;

		const auto& Layout = InGrid.GetLayout();
		const auto Farm = Layout.WorldToTile(Bed->GetActorLocation());
		TArray<int32> Steps;
		Steps.Init(INDEX_NONE, Layout.NumTiles());
		TArray<FIntPoint> Queue;
		for (int32 Y = -FarmRadiusTiles; Y <= FarmRadiusTiles; ++Y)
		{
			for (int32 X = -FarmRadiusTiles; X <= FarmRadiusTiles; ++X)
			{
				const auto Tile = Farm + FIntPoint(X, Y);
				const auto* Data = InGrid.FindTile(Tile);
				if (!Data || Data->Type != ETileType::Road) continue;
				Steps[Layout.ToIndex(Tile)] = 0;
				Queue.Add(Tile);
			}
		}
		for (int32 Head = 0; Head < Queue.Num(); ++Head)
		{
			const auto Tile = Queue[Head];
			const int32 Walked = Steps[Layout.ToIndex(Tile)];
			for (const auto& Offset : FTileGrid::GetCardinalOffsets())
			{
				const auto Next = Tile + Offset;
				if (Next == InCentre) return Walked + 1;
				const auto* Data = InGrid.FindTile(Next);
				if (!Data || Data->Type != ETileType::Road || Steps[Layout.ToIndex(Next)] != INDEX_NONE) continue;
				if (!TileReachability::CanStep(InGrid.GetTile(Tile), *Data, Offset)) continue;
				Steps[Layout.ToIndex(Next)] = Walked + 1;
				Queue.Add(Next);
			}
		}
		return INDEX_NONE;
	}

	void LogFarmer(const UWorld* InWorld)
	{
		const auto* Controller = FindController(InWorld);
		const auto* DayCycle = InWorld ? InWorld->GetSubsystem<UDayCycleSubsystem>() : nullptr;
		if (!Controller || !Controller->GetFarmer() || !DayCycle) return;

		FString Items;
		for (const auto& Stack : Controller->GetFarmer()->GetInventory().GetStacks())
		{
			Items += FString::Printf(TEXT(" %s %s x%d"), Stack.Kind == EItemKind::Seed ? TEXT("seed") : TEXT("item"), *GetNameSafe(Stack.Crop), Stack.Count);
		}
		UE_LOG(LogCFGVillageDebug, Display, TEXT("Day %d, hour %.2f, money %d, carrying:%s"), DayCycle->GetDay(),
			FarmCalendar::ToClockHour(DayCycle->GetTimeOfDay01()), Controller->GetFarmer()->GetMoney(), Items.IsEmpty() ? TEXT(" nothing") : *Items);
	}

	void Report(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		LogFarmer(InWorld);
		const auto* Tiles = InWorld ? InWorld->GetSubsystem<UTileWorldSubsystem>() : nullptr;
		if (!Tiles || !Tiles->HasTiles()) return;

		int32 Stations = 0;
		for (TActorIterator<AFarmStation> It(InWorld); It; ++It) ++Stations;
		UE_LOG(LogCFGVillageDebug, Display, TEXT("%d stations, the village stalls included"), Stations);

		const auto Villages = FindVillages(InWorld);
		for (int32 Index = 0; Index < Villages.Num(); ++Index)
		{
			const auto& Plan = Villages[Index]->GetPlan();
			FString Buildings;
			for (const auto& Building : Plan.Buildings)
			{
				Buildings += FString::Printf(TEXT(" %s(%d,%d)"), *StaticEnum<EVillageBuildingKind>()->GetNameStringByValue(static_cast<int64>(Building.Kind)), Building.NW.X, Building.NW.Y);
			}
			FString Posts;
			for (const auto& Post : Villages[Index]->GetPosts())
			{
				Posts += FString::Printf(TEXT(" %s(%d,%d)"), Post.bIndoors ? TEXT("in") : TEXT("out"), Post.Tile.X, Post.Tile.Y);
			}
			const auto* Stall = Villages[Index]->GetStall();
			UE_LOG(LogCFGVillageDebug, Display, TEXT("Village %d at (%d, %d): road from the farm %d tiles, stall %s, villagers%s, buildings%s"),
				Index, Plan.Centre.X, Plan.Centre.Y, MeasureRoad(*InWorld, Tiles->GetGrid(), Plan.Centre),
				!Stall ? TEXT("missing") : Stall->IsOpen() ? TEXT("open") : TEXT("closed"), *Posts, *Buildings);
		}
	}

	// Names what keeps the farmer from standing at this spot.
	void LogBlockers(const UWorld& InWorld, const ACharacter& InCharacter, const FVector& InLocation)
	{
		TArray<FOverlapResult> Overlaps;
		FCollisionQueryParams Params;
		Params.AddIgnoredActor(&InCharacter);
		const auto* Capsule = InCharacter.GetCapsuleComponent();
		InWorld.OverlapMultiByChannel(Overlaps, InLocation, FQuat::Identity, Capsule->GetCollisionObjectType(), Capsule->GetCollisionShape(), Params);
		for (const auto& Overlap : Overlaps)
		{
			if (!Overlap.bBlockingHit) continue;
			const auto* Mesh = Cast<UStaticMeshComponent>(Overlap.GetComponent());
			UE_LOG(LogCFGVillageDebug, Display, TEXT("  in the way: %s, %s, mesh %s, instance %d"), *GetNameSafe(Overlap.GetActor()),
				*GetNameSafe(Overlap.GetComponent()), *GetNameSafe(Mesh ? Mesh->GetStaticMesh() : nullptr), Overlap.ItemIndex);
		}
	}

	bool PutFarmer(UWorld* InWorld, const FIntPoint& InTile, const FIntPoint& InLookAt)
	{
		const auto* Controller = FindController(InWorld);
		auto* Character = Controller ? Cast<ACharacter>(Controller->GetPawn()) : nullptr;
		const auto* Tiles = InWorld ? InWorld->GetSubsystem<UTileWorldSubsystem>() : nullptr;
		const auto* Tile = Tiles ? Tiles->GetGrid().FindTile(InTile) : nullptr;
		if (!Character || !Tile) return false;

		const auto& Grid = Tiles->GetGrid();
		auto Location = Grid.GetLayout().TileCenter(InTile, Tile->Height);
		if (UTerrainSettings::UseSmoothTerrain()) Location.Z = TileTerrain::GetSurfaceZ(Grid, GetDefault<UTerrainSettings>()->Shape, FVector2D(Location));
		constexpr double ClearanceCm = 5.0;
		Location.Z += Character->GetDefaultHalfHeight() + ClearanceCm;
		const auto Look = InLookAt - InTile;
		const auto bMoved = Character->TeleportTo(Location, FVector(Look.X, Look.Y, 0.0).Rotation());
		UE_LOG(LogCFGVillageDebug, Display, TEXT("Farmer put on (%d, %d): %s"), InTile.X, InTile.Y, bMoved ? TEXT("done") : TEXT("no room"));
		if (!bMoved) LogBlockers(*InWorld, *Character, Location);
		return bMoved;
	}

	void GoToStall(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		const auto* Village = FindVillage(InArgs, InWorld);
		if (!Village) return;
		for (const auto& Building : Village->GetPlan().Buildings)
		{
			if (Building.Kind != EVillageBuildingKind::SeedStall) continue;

			// Before the counter, else beside that tile or one step back, like a player who finds it taken.
			const auto Door = VillagePosts::GetDoorTile(Building);
			const auto Out = TileData::GetDirectionOffset(Building.Facing);
			const FIntPoint Side(Out.Y, Out.X);
			for (const auto& Tile : { Door, Door + Side, Door - Side, Door + Out }) if (PutFarmer(InWorld, Tile, Building.GetCentre())) return;
		}
	}

	void GoToWell(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		const auto* Village = FindVillage(InArgs, InWorld);
		const auto* Tiles = InWorld ? InWorld->GetSubsystem<UTileWorldSubsystem>() : nullptr;
		if (!Village || !Tiles) return;

		// The nearest free tile that is not on the square itself.
		constexpr int32 NearestTiles = 2;
		constexpr int32 FarthestTiles = 6;
		const auto Centre = Village->GetPlan().Centre;
		for (int32 Ring = NearestTiles; Ring <= FarthestTiles; ++Ring)
		{
			for (int32 Side = -Ring; Side <= Ring; ++Side)
			{
				const auto Tile = Centre + FIntPoint(Side, Ring);
				const auto* Data = Tiles->GetGrid().FindTile(Tile);
				if (!Data || !TileReachability::IsWalkable(*Data) || Data->HasFlag(ETileFlags::Occupied)) continue;
				PutFarmer(InWorld, Tile, Centre);
				return;
			}
		}
	}

	void Buy(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		auto* Controller = FindController(InWorld);
		const APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
		if (!Pawn) return;

		AFarmStation* Nearest = nullptr;
		for (const auto* Village : FindVillages(InWorld))
		{
			auto* Stall = Village->GetStall();
			if (Stall && (!Nearest || Stall->GetDistanceTo(Pawn) < Nearest->GetDistanceTo(Pawn))) Nearest = Stall;
		}
		if (!Nearest) return;

		LogFarmer(InWorld);
		const auto bBought = Controller->TapStation(*Nearest);
		UE_LOG(LogCFGVillageDebug, Display, TEXT("Tapped the stall: %s"), bBought ? TEXT("bought") : TEXT("nothing happened"));
		LogFarmer(InWorld);
	}

	void SetTime(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		auto* DayCycle = InWorld ? InWorld->GetSubsystem<UDayCycleSubsystem>() : nullptr;
		if (!DayCycle || InArgs.Num() < 2) return;
		const auto Share = (FCString::Atof(*InArgs[1]) - FarmCalendar::DayStartHour) / (FarmCalendar::DayEndHour - FarmCalendar::DayStartHour);
		DayCycle->RestoreTime(FCString::Atoi(*InArgs[0]), FMath::Clamp(Share, 0.f, 1.f) * UDayCycleSubsystem::GetDayLengthSeconds());
	}

	FAutoConsoleCommandWithWorldAndArgs ReportCommand(TEXT("CFG.Village.Report"),
		TEXT("Logs the clock, the money and every village: buildings, road from the farm, villagers, stall."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Report));
	FAutoConsoleCommandWithWorldAndArgs GoToStallCommand(TEXT("CFG.Village.GoToStall"),
		TEXT("Puts the farmer at the counter of village N's seed stall."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&GoToStall));
	FAutoConsoleCommandWithWorldAndArgs GoToWellCommand(TEXT("CFG.Village.GoToWell"),
		TEXT("Puts the farmer near village N's well."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&GoToWell));
	FAutoConsoleCommandWithWorldAndArgs BuyCommand(TEXT("CFG.Village.Buy"),
		TEXT("Taps the nearest village stall like the player would."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Buy));
	FAutoConsoleCommandWithWorldAndArgs SetTimeCommand(TEXT("CFG.Village.SetTime"),
		TEXT("Sets the day and the clock hour (6..26). No night runs."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&SetTime));
}

#endif // !UE_BUILD_SHIPPING
