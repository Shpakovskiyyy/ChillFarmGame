// Dev console commands for checking the villages in a running game without a hand on the mouse:
//   CFG.Village.Report         the clock, the money, and per village: its buildings, the road from the farm,
//                              the villagers and the stall; then friends and orders
//   CFG.Village.Routes         how far everyone walks from the square to work, and who has no way there
//   CFG.Village.Week           what everyone in the home village plans for the seven days from today
//   CFG.Village.Chats          how often villagers chatted and called out to the farmer, and what is being said
//   CFG.Village.GoToStall [N]  puts the farmer at the counter of village N's stall (0 is the first)
//   CFG.Village.GoToWell [N]   puts the farmer a few tiles from village N's well
//   CFG.Village.View [N] [tiles] [pitch] [yaw]  looks at village N from that far; without a number, back to the farmer
//   CFG.Village.Buy            taps the nearest stall, through the same checks as the player's own tap
//   CFG.Village.Talk N         talks to villager N (0..5) of the home village, walking up to them
//   CFG.Village.People         who lives in the home village: names, traits, pasts, wants, secrets and ties
//   CFG.Village.News           what each of them knows of the farmer's deeds today, and who told them
//   CFG.Village.Story [Next N] the stories so far; Next begins one or does its step, with answer N
//   CFG.Village.Gift N         gives them the first thing carried that makes a gift
//   CFG.Village.Carry Id N     puts N of a goods item, a fish or a crop (Wood, Trout, Wheat) into the farmer's hands
//   CFG.Village.Work           fells the nearest tree, then tills, plants and waters a tile beside it
//   CFG.Village.SetTime D H    sets the day and the clock hour (6..26); no night runs

#include "ChillFarmGamePlayerController.h"
#include "ClickTrace.h"
#include "CraftBook.h"
#include "CropBook.h"
#include "CropType.h"
#include "DayCycleSubsystem.h"
#include "FarmActions.h"
#include "FarmCalendar.h"
#include "FarmItems.h"
#include "FarmStation.h"
#include "FarmerComponent.h"
#include "FishType.h"
#include "ItemRules.h"
#include "ItemType.h"
#include "TerrainSettings.h"
#include "TileFarming.h"
#include "TileReachability.h"
#include "TileTerrain.h"
#include "TileWorldSubsystem.h"
#include "Village.h"
#include "VillageLifeSubsystem.h"
#include "VillageMemory.h"
#include "VillagePeople.h"
#include "VillageStories.h"
#include "VillageStation.h"
#include "VillageWalk.h"
#include "VillagerPosts.h"
#include "WeatherSubsystem.h"

#include "Camera/CameraActor.h"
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

	void LogLife(const UWorld* InWorld)
	{
		const auto* Village = InWorld ? InWorld->GetSubsystem<UVillageLifeSubsystem>() : nullptr;
		const auto* DayCycle = InWorld ? InWorld->GetSubsystem<UDayCycleSubsystem>() : nullptr;
		const auto* Weather = InWorld ? InWorld->GetSubsystem<UWeatherSubsystem>() : nullptr;
		if (!Village || !DayCycle) return;

		const auto& Life = Village->GetLife();
		FString Friends;
		for (const auto& Entry : Life.Friends.Entries)
		{
			if (Entry.Points > 0) Friends += FString::Printf(TEXT(" %s %d"), *VillageLife::GetVillagerName(Entry.Villager).ToString(), Entry.Points);
		}
		FString Orders;
		for (const auto& Order : VillageLife::GetOrders(Weather && Weather->HasSeed() ? Weather->GetSeed() : 0, DayCycle->GetDay(), Life.GetRank()))
		{
			Orders += FString::Printf(TEXT(" %s x%d for %dg until day %d%s"), *ItemRules::GetName(Order.Item).ToString(), Order.Count, Order.Reward, Order.LastDay,
				Life.IsFilled(Order.Slot, DayCycle->GetDay()) ? TEXT(" (filled)") : TEXT(""));
		}
		UE_LOG(LogCFGVillageDebug, Display, TEXT("Village rank %d, donated %d, friends:%s, orders:%s"), Life.GetRank(), Life.Donated,
			Friends.IsEmpty() ? TEXT(" none") : *Friends, *Orders);
	}

	void LogFarmer(const UWorld* InWorld)
	{
		const auto* Controller = FindController(InWorld);
		const auto* DayCycle = InWorld ? InWorld->GetSubsystem<UDayCycleSubsystem>() : nullptr;
		if (!Controller || !Controller->GetFarmer() || !DayCycle) return;

		FString Items;
		for (const auto& Stack : Controller->GetFarmer()->GetInventory().GetStacks())
		{
			Items += FString::Printf(TEXT(" %s %s x%d"), Stack.Kind == EItemKind::Seed ? TEXT("seed") : TEXT("item"), *ItemRules::GetName(Stack.GetKey()).ToString(), Stack.Count);
		}
		UE_LOG(LogCFGVillageDebug, Display, TEXT("Day %d, hour %.2f, money %d, carrying:%s"), DayCycle->GetDay(),
			FarmCalendar::ToClockHour(DayCycle->GetTimeOfDay01()), Controller->GetFarmer()->GetMoney(), Items.IsEmpty() ? TEXT(" nothing") : *Items);
	}

	// From how many of eight sides a click on this spot hits the station. The player turns the camera, so a house on
	// one side is no trouble.
	FString Click(const UWorld& InWorld, const FVector& InSpot, const AFarmStation& InStation)
	{
		constexpr double Back = 700.0;
		constexpr double Up = 700.0;
		constexpr int32 Sides = 8;
		int32 Hits = 0;
		FString Blockers;
		for (int32 Side = 0; Side < Sides; ++Side)
		{
			const auto Start = InSpot + FRotator(0.0, Side * 360.0 / Sides, 0.0).RotateVector(FVector(Back, 0.0, Up));
			FHitResult Hit;
			const auto bHit = ClickTrace::Trace(InWorld, Start, InSpot + (InSpot - Start) * 0.2, FCollisionQueryParams(SCENE_QUERY_STAT(VillageClick), true), Hit);
			if (bHit && Hit.GetActor() == &InStation) ++Hits;
			else Blockers += TEXT(" ") + (bHit ? GetNameSafe(Hit.GetActor()) : FString(TEXT("nothing")));
		}
		const auto Reached = FString::Printf(TEXT("%d of %d"), Hits, Sides);
		return Blockers.IsEmpty() ? Reached : FString::Printf(TEXT("%s (else%s)"), *Reached, *Blockers);
	}

	void LogClicks(const UWorld& InWorld, const AVillage& InVillage)
	{
		FString Clicks;
		const FVector Chest(0.0, 0.0, 120.0);
		for (int32 Villager = 0; Villager < InVillage.GetPosts().Num(); ++Villager)
		{
			const auto* Person = InVillage.GetPerson(Villager);
			if (!Person || InVillage.GetPosts()[Villager].bIndoors) continue;
			Clicks += FString::Printf(TEXT(" villager %d -> %s,"), Villager, *Click(InWorld, Person->GetActorLocation() + Chest, *Person));
		}
		if (const auto* Stall = InVillage.GetStall())
		{
			// The seller stands before its front, its own +X, while it is open.
			const auto Counter = Stall->GetActorLocation() + FVector(0.0, 0.0, 40.0);
			const auto Side = Stall->GetActorRightVector() * 30.0 * Stall->GetActorScale3D().Y;
			Clicks += FString::Printf(TEXT(" stall's middle -> %s, sides -> %s and %s,"), *Click(InWorld, Counter, *Stall),
				*Click(InWorld, Counter + Side, *Stall), *Click(InWorld, Counter - Side, *Stall));
		}
		if (const auto* Board = InVillage.GetBoard()) Clicks += FString::Printf(TEXT(" board -> %s"), *Click(InWorld, Board->GetActorLocation() + Chest, *Board));
		UE_LOG(LogCFGVillageDebug, Display, TEXT("Sides a click reaches it from:%s"), *Clicks);
	}

	void Report(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		LogFarmer(InWorld);
		LogLife(InWorld);
		const auto* Tiles = InWorld ? InWorld->GetSubsystem<UTileWorldSubsystem>() : nullptr;
		if (!Tiles || !Tiles->HasTiles()) return;

		int32 Stations = 0;
		for (TActorIterator<AFarmStation> It(InWorld); It; ++It) ++Stations;
		UE_LOG(LogCFGVillageDebug, Display, TEXT("%d stations, the village stalls included"), Stations);

		const auto Villages = FindVillages(InWorld);
		if (!Villages.IsEmpty()) LogClicks(*InWorld, *Villages[0]);
		for (int32 Index = 0; Index < Villages.Num(); ++Index)
		{
			const auto& Plan = Villages[Index]->GetPlan();
			FString Buildings;
			for (const auto& Building : Plan.Buildings)
			{
				Buildings += FString::Printf(TEXT(" %s(%d,%d)"), *StaticEnum<EVillageBuildingKind>()->GetNameStringByValue(static_cast<int64>(Building.Kind)), Building.NW.X, Building.NW.Y);
			}
			FString Posts;
			const auto Now = Villages[Index]->GetPosts();
			for (int32 Villager = 0; Villager < Now.Num(); ++Villager)
			{
				const auto& Post = Now[Villager];
				const auto Goal = Villages[Index]->GetGoal(Villager);
				Posts += FString::Printf(TEXT(" %s(%d,%d)"), Post.bIndoors ? TEXT("in") : TEXT("out"), Post.Tile.X, Post.Tile.Y);
				if (!(Post == Goal)) Posts += FString::Printf(TEXT("->%s(%d,%d)"), Goal.bIndoors ? TEXT("in") : TEXT("out"), Goal.Tile.X, Goal.Tile.Y);
			}
			const auto* Stall = Villages[Index]->GetStall();
			UE_LOG(LogCFGVillageDebug, Display, TEXT("Village %d at (%d, %d): road from the farm %d tiles, stall %s, villagers%s, buildings%s"),
				Index, Plan.Centre.X, Plan.Centre.Y, MeasureRoad(*InWorld, Tiles->GetGrid(), Plan.Centre),
				!Stall ? TEXT("missing") : Stall->IsOpen() ? TEXT("open") : TEXT("closed"), *Posts, *Buildings);
		}
	}

	// How far each villager walks from the square to work, and with how wide a search the way is found.
	void Routes(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		const auto* Tiles = InWorld ? InWorld->GetSubsystem<UTileWorldSubsystem>() : nullptr;
		if (!Tiles || !Tiles->HasTiles()) return;

		constexpr int32 OpenDay = 2;
		constexpr float WorkHour = 10.f;
		constexpr float LunchHour = 12.5f;
		const auto& Grid = Tiles->GetGrid();
		const auto Villages = FindVillages(InWorld);
		for (int32 Index = 0; Index < Villages.Num(); ++Index)
		{
			const auto& Plan = Villages[Index]->GetPlan();
			const auto Square = VillagePosts::GetPosts(Plan, Grid, OpenDay, LunchHour, false);
			const auto Work = VillagePosts::GetPosts(Plan, Grid, OpenDay, WorkHour, false);
			FString Ways;
			for (int32 Villager = 0; Villager < Work.Num(); ++Villager)
			{
				Ways += FString::Printf(TEXT(" %d:"), Villager);
				FVillageRoute Route;
				for (const int32 Margin : { VillageWalk::SearchMargin, VillageWalk::SearchMargin * 3 })
				{
					Route = VillageWalk::FindRoute(Grid, Square[Villager].Tile, Work[Villager].Tile, Margin);
					if (!Route.bFound) continue;

					Ways += FString::Printf(TEXT("%d tiles"), Route.Tiles.Num());
					if (Margin > VillageWalk::SearchMargin) Ways += FString::Printf(TEXT(" (only within %d)"), Margin);
					break;
				}
				if (!Route.bFound) Ways += TEXT("no way");
			}
			UE_LOG(LogCFGVillageDebug, Display, TEXT("Village %d, square to work:%s"), Index, *Ways);
		}
	}

	void LogWeek(UWorld* InWorld)
	{
		const auto* Village = FindVillage({}, InWorld);
		if (!Village) return;

		constexpr const TCHAR* Names[] = { TEXT("home"), TEXT("work"), TEXT("square"), TEXT("friend"), TEXT("water"), TEXT("stroll"), TEXT("visit") };
		const auto& Folk = Village->GetFolk();
		UE_LOG(LogCFGVillageDebug, Display, TEXT("%d spots by the water, %d to stroll to"), Village->GetSpots().Water.Num(), Village->GetSpots().Stroll.Num());
		constexpr int32 Days = 7;
		for (int32 Step = 0; Step < Days; ++Step)
		{
			const auto Day = VillageDays::Make(Folk, Village->GetPlanSeed(), Village->GetToday().Day + Step);
			for (int32 Villager = 0; Villager < Day.Outings.Num(); ++Villager)
			{
				FString Text;
				for (const auto& Outing : Day.Outings[Villager])
				{
					Text += FString::Printf(TEXT(" %.1f-%.1f %s"), Outing.From, Outing.To, Names[static_cast<int32>(Outing.Activity)]);
					if (Folk.People.IsValidIndex(Outing.With)) Text += FString::Printf(TEXT(" %s"), *Folk.People[Outing.With].Name.ToString());
				}
				UE_LOG(LogCFGVillageDebug, Display, TEXT("Day %d, %s:%s"), Day.Day, *Folk.People[Villager].Name.ToString(), Text.IsEmpty() ? TEXT(" as usual") : *Text);
			}
		}
	}

	void LogChats(UWorld* InWorld)
	{
		const auto* Village = FindVillage({}, InWorld);
		if (!Village) return;
		UE_LOG(LogCFGVillageDebug, Display, TEXT("%d chats, %d calls"), Village->GetChatCount(), Village->GetCallCount());
		for (const auto& Speech : Village->GetSpeeches()) UE_LOG(LogCFGVillageDebug, Display, TEXT("  %d: %s"), Speech.Villager, *Speech.Text.ToString());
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

	// Before the door or counter, else beside that tile or one step back, like a player who finds it taken.
	bool GoToDoor(const FVillageBuilding& InBuilding, UWorld* InWorld)
	{
		const auto Door = VillagePosts::GetDoorTile(InBuilding);
		const auto Out = TileData::GetDirectionOffset(InBuilding.Facing);
		const FIntPoint Side(Out.Y, Out.X);
		for (const auto& Tile : { Door, Door + Side, Door - Side, Door + Out }) if (PutFarmer(InWorld, Tile, InBuilding.GetCentre())) return true;
		return false;
	}

	void GoToStall(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		const auto* Village = FindVillage(InArgs, InWorld);
		if (!Village) return;
		for (const auto& Building : Village->GetPlan().Buildings) if (Building.Kind == EVillageBuildingKind::SeedStall && GoToDoor(Building, InWorld)) return;
	}

	void GoToBuilding(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		const auto* Village = FindVillage(InArgs, InWorld);
		const int32 Index = InArgs.Num() > 1 ? FCString::Atoi(*InArgs[1]) : 0;
		if (Village && Village->GetPlan().Buildings.IsValidIndex(Index)) GoToDoor(Village->GetPlan().Buildings[Index], InWorld);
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

	// Walks up to a villager of the home village and taps them, or gives them the first thing they take.
	void Meet(const TArray<FString>& InArgs, UWorld* InWorld, EStationVerb InVerb)
	{
		auto* Controller = FindController(InWorld);
		const auto* Village = FindVillage({}, InWorld);
		const auto* Tiles = InWorld ? InWorld->GetSubsystem<UTileWorldSubsystem>() : nullptr;
		auto* Person = Village ? Village->GetPerson(InArgs.IsEmpty() ? 0 : FCString::Atoi(*InArgs[0])) : nullptr;
		FIntPoint Tile;
		if (!Controller || !Controller->GetFarmer() || !Person || !Tiles || !Tiles->FindTileAt(Person->GetActorLocation(), &Tile)) return;

		for (int32 Side = 0; Side < 4; ++Side)
		{
			const auto Beside = Tile + TileData::GetDirectionOffset(static_cast<ETileDirection>(Side));
			const auto* Data = Tiles->GetGrid().FindTile(Beside);
			if (Data && TileReachability::IsWalkable(*Data) && !Data->HasFlag(ETileFlags::Occupied) && PutFarmer(InWorld, Beside, Tile)) break;
		}

		const auto Context = Person->MakeContext(Controller->GetFarmer());
		const auto Options = FarmStations::GetOptions(Person->GetKind(), {}, Context);
		const auto* Option = Options.FindByPredicate([InVerb](const FStationOption& InOption) { return InOption.Verb == InVerb; });
		const auto bDone = InVerb == EStationVerb::Talk ? Controller->TapStation(*Person) : Option && Controller->UseStation(*Person, *Option);
		UE_LOG(LogCFGVillageDebug, Display, TEXT("%s: %s"), Option ? *Option->Label.ToString() : TEXT("Nothing to give"),
			bDone ? *VillageStation::GetMessage(*Option, Context).ToString() : TEXT("not done"));
	}

	void Carry(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		const auto* Controller = FindController(InWorld);
		if (Controller && Controller->GetFarmer() && InArgs.Num() == 2)
		{
			const FName Id(*InArgs[0]);
			const auto* Item = UCraftBook::Get().FindItem(Id);
			for (const auto* Fish : FarmItems::GetFish()) if (!Item && Fish->GetItemId() == Id) Item = Fish;
			const auto* Crop = UCropBook::Get().FindCrop(Id);
			const auto Carried = Item ? FItemKey::OfGoods(Item) : FItemKey::OfCrop(EItemKind::Produce, Crop);
			if (Carried.IsValid()) Controller->GetFarmer()->AddItem(Carried, FCString::Atoi(*InArgs[1]));
		}
		LogFarmer(InWorld);
	}

	// The nearest tile around the pawn where the action is allowed.
	TOptional<FIntPoint> FindTileFor(const AChillFarmGamePlayerController& InController, const FTileGrid& InGrid,
		TileFarming::EFarmAction InAction, const FFarmToolSlot& InSlot, const FIntPoint& InFrom, int32 InRadius)
	{
		for (int32 Ring = 1; Ring <= InRadius; ++Ring)
		{
			for (int32 Y = -Ring; Y <= Ring; ++Y)
			{
				for (int32 X = -Ring; X <= Ring; ++X)
				{
					if (FMath::Max(FMath::Abs(X), FMath::Abs(Y)) != Ring) continue;
					const auto Tile = InFrom + FIntPoint(X, Y);
					const auto* Data = InGrid.FindTile(Tile);
					if (Data && TileFarming::IsActionAllowed(InAction, *Data, FarmActions::MakeInput(*InController.GetFarmer(), Tile, InSlot))) return Tile;
				}
			}
		}
		return {};
	}

	void Work(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		using TileFarming::EFarmAction;
		constexpr int32 SearchRadius = 60;
		constexpr int32 MostHits = 20;
		auto* Controller = FindController(InWorld);
		const auto* Tiles = InWorld ? InWorld->GetSubsystem<UTileWorldSubsystem>() : nullptr;
		FIntPoint Standing;
		if (!Controller || !Controller->GetFarmer() || !Controller->GetPawn() || !Tiles || !Tiles->FindTileAt(Controller->GetPawn()->GetActorLocation(), &Standing)) return;

		const auto& Grid = Tiles->GetGrid();
		const auto Axe = FFarmToolSlot::MakeTool(EFarmTool::Axe);
		const auto Tree = FindTileFor(*Controller, Grid, EFarmAction::Chop, Axe, Standing, SearchRadius);
		if (Tree)
		{
			for (int32 Side = 0; Side < 4; ++Side)
			{
				const auto Beside = *Tree + TileData::GetDirectionOffset(static_cast<ETileDirection>(Side));
				const auto* Data = Grid.FindTile(Beside);
				if (Data && TileReachability::IsWalkable(*Data) && !Data->HasFlag(ETileFlags::Occupied) && PutFarmer(InWorld, Beside, *Tree)) break;
			}
			int32 Hits = 0;
			while (Hits < MostHits && Controller->PerformFarmAction(EFarmAction::Chop, *Tree, Axe)) ++Hits;
			UE_LOG(LogCFGVillageDebug, Display, TEXT("Tree at (%d, %d): %d hits"), Tree->X, Tree->Y, Hits);
		}

		const auto Hoe = FFarmToolSlot::MakeTool(EFarmTool::Hoe);
		const auto Seeds = Controller->GetFarmer()->GetInventory().GetSeedCrops();
		Tiles->FindTileAt(Controller->GetPawn()->GetActorLocation(), &Standing);
		const auto Field = FindTileFor(*Controller, Grid, EFarmAction::Till, Hoe, Standing, 1);
		if (!Field || Seeds.IsEmpty())
		{
			UE_LOG(LogCFGVillageDebug, Display, TEXT("No tile to till or no seeds"));
			return;
		}
		const auto bTilled = Controller->PerformFarmAction(EFarmAction::Till, *Field, Hoe);
		const auto bPlanted = Controller->PerformFarmAction(EFarmAction::Plant, *Field, FFarmToolSlot::MakeSeeds(Seeds[0]));
		const auto bWatered = Controller->PerformFarmAction(EFarmAction::Water, *Field, FFarmToolSlot::MakeTool(EFarmTool::WateringCan));
		UE_LOG(LogCFGVillageDebug, Display, TEXT("Field at (%d, %d): tilled %d, planted %d, watered %d"), Field->X, Field->Y, bTilled, bPlanted, bWatered);
	}

	// The ground is drawn round the farmer only, so they have to be in the village.
	void View(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		auto* Controller = FindController(InWorld);
		if (!Controller) return;
		if (InArgs.IsEmpty())
		{
			Controller->SetViewTarget(Controller->GetPawn());
			return;
		}

		const auto* Village = FindVillage(InArgs, InWorld);
		const auto* Tiles = InWorld->GetSubsystem<UTileWorldSubsystem>();
		if (!Village || !Tiles) return;
		const auto GetNumber = [&InArgs](int32 InIndex, float InElse) { return InArgs.IsValidIndex(InIndex) ? FCString::Atof(*InArgs[InIndex]) : InElse; };
		const auto& Layout = Tiles->GetGrid().GetLayout();
		const auto& Plan = Village->GetPlan();
		const FRotator Rotation(GetNumber(2, -45.f), GetNumber(3, 0.f), 0.f);
		const auto Square = Layout.TileCenter(Plan.Centre, Tiles->GetGrid().GetTile(Plan.Centre).Height);
		const auto Location = Square - Rotation.Vector() * GetNumber(1, 40.f) * Layout.TileSize;
		auto* Camera = InWorld->SpawnActor<ACameraActor>(Location, Rotation);
		if (Camera) Controller->SetViewTarget(Camera);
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

	// The people after their stories.
	FVillageCast GetFolk(const UWorld& InWorld, const UWeatherSubsystem& InWeather)
	{
		const auto* Village = InWorld.GetSubsystem<UVillageLifeSubsystem>();
		return Village ? VillageStories::GetPeople(InWeather.GetSeed(), Village->GetLife().Stories, Village->GetLife().Residents) : VillagePeople::Make(InWeather.GetSeed());
	}

	// Numbers are the places in the enums of VillagePeople.h.
	void LogPeople(UWorld* InWorld)
	{
		const auto* Weather = InWorld ? InWorld->GetSubsystem<UWeatherSubsystem>() : nullptr;
		if (!Weather || !Weather->HasSeed()) return;
		const auto Folk = GetFolk(*InWorld, *Weather);
		for (int32 Villager = 0; Villager < Folk.People.Num(); ++Villager)
		{
			const auto& Person = Folk.People[Villager];
			FString Ties;
			for (int32 Other = 0; Other < Folk.People.Num(); ++Other)
			{
				if (Other != Villager) Ties += FString::Printf(TEXT(" %s=%d"), *Folk.People[Other].Name.ToString(), static_cast<int32>(Folk.GetTie(Villager, Other)));
			}
			UE_LOG(LogCFGVillageDebug, Display, TEXT("%d %s, %s, %d years old. %s. %s. Want %d, secret %d, ties%s"), Villager, *Person.Name.ToString(),
				*VillageLife::GetVillagerName(Villager).ToString(), Person.Age, *VillagePeople::DescribeTraits(Person).ToString(), *VillagePeople::DescribePast(Person).ToString(),
				static_cast<int32>(Person.Want), static_cast<int32>(Person.Secret), *Ties);
		}
	}

	void LogNews(UWorld* InWorld)
	{
		const auto* Weather = InWorld ? InWorld->GetSubsystem<UWeatherSubsystem>() : nullptr;
		const auto* Village = InWorld ? InWorld->GetSubsystem<UVillageLifeSubsystem>() : nullptr;
		const auto* DayCycle = InWorld ? InWorld->GetSubsystem<UDayCycleSubsystem>() : nullptr;
		if (!Weather || !Weather->HasSeed() || !Village || !DayCycle) return;

		const auto Folk = GetFolk(*InWorld, *Weather);
		const auto GetName = [&Folk](int32 InVillager) { return Folk.People.IsValidIndex(InVillager) ? Folk.People[InVillager].Name.ToString() : FString(TEXT("nobody")); };
		UE_LOG(LogCFGVillageDebug, Display, TEXT("Day %d, %d deeds remembered"), DayCycle->GetDay(), Village->GetLife().Deeds.Num());
		for (int32 Villager = 0; Villager < Folk.People.Num(); ++Villager)
		{
			for (const auto& Memory : VillageMemory::GetMemories(Village->GetLife().Deeds, Folk, Villager, DayCycle->GetDay()))
			{
				UE_LOG(LogCFGVillageDebug, Display, TEXT("%s knows: %s for %s on day %d (%s), told by %s"), *GetName(Villager),
					*StaticEnum<EVillageDeed>()->GetNameStringByValue(static_cast<int64>(Memory.Deed.Kind)), *GetName(Memory.Deed.About), Memory.Deed.Day,
					*Memory.Deed.Thing.ToString(), *GetName(Memory.Teller));
			}
		}
	}

	// "Next" begins a story or does its step, "Next 2" with the third answer. Nothing is handed over.
	void TellStory(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		const auto* Weather = InWorld ? InWorld->GetSubsystem<UWeatherSubsystem>() : nullptr;
		auto* Village = InWorld ? InWorld->GetSubsystem<UVillageLifeSubsystem>() : nullptr;
		const auto* DayCycle = InWorld ? InWorld->GetSubsystem<UDayCycleSubsystem>() : nullptr;
		if (!Weather || !Weather->HasSeed() || !Village || !DayCycle) return;

		auto& Life = Village->Change();
		if (InArgs.Num() > 0 && InArgs[0] == TEXT("Next") && !VillageStories::TryStart(Life, GetFolk(*InWorld, *Weather), Weather->GetSeed(), DayCycle->GetDay(), true))
		{
			const auto* Step = VillageStories::GetStep(Life.Stories);
			const int32 Answers = Step ? Step->Answers.Num() : 0;
			VillageStories::Advance(Life, DayCycle->GetDay(), FMath::Clamp(InArgs.Num() > 1 ? FCString::Atoi(*InArgs[1]) : 0, 0, FMath::Max(0, Answers - 1)));
		}

		const auto Folk = GetFolk(*InWorld, *Weather);
		for (const auto& Record : Life.Stories)
		{
			UE_LOG(LogCFGVillageDebug, Display, TEXT("%s: %s, step %d since day %d, answer %d%s"), *Record.Story.ToString(),
				*VillageStories::FormatNames(FText::AsCultureInvariant(FString(TEXT("{First} and {Second}"))), Record, Folk).ToString(), Record.Step, Record.StepDay, Record.Choice,
				Record.bDone ? TEXT(", done") : TEXT(""));
		}
		UE_LOG(LogCFGVillageDebug, Display, TEXT("Now: %s"), VillageStories::GetStep(Life.Stories) ? *VillageStories::DescribeStep(Life.Stories, Folk).ToString() : TEXT("no story"));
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
	FAutoConsoleCommandWithWorldAndArgs RoutesCommand(TEXT("CFG.Village.Routes"),
		TEXT("Logs how far each villager of every village walks from the square to work, and who has no way there."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Routes));
	FAutoConsoleCommandWithWorld WeekCommand(TEXT("CFG.Village.Week"),
		TEXT("Logs what everyone in the home village plans for the seven days from today."),
		FConsoleCommandWithWorldDelegate::CreateStatic(&LogWeek));
	FAutoConsoleCommandWithWorld ChatsCommand(TEXT("CFG.Village.Chats"),
		TEXT("Logs how often villagers of the home village chatted and called out to the farmer, and what is being said."),
		FConsoleCommandWithWorldDelegate::CreateStatic(&LogChats));
	FAutoConsoleCommandWithWorldAndArgs GoToStallCommand(TEXT("CFG.Village.GoToStall"),
		TEXT("Puts the farmer at the counter of village N's seed stall."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&GoToStall));
	FAutoConsoleCommandWithWorldAndArgs GoToBuildingCommand(TEXT("CFG.Village.GoToBuilding"),
		TEXT("CFG.Village.GoToBuilding [village] [building]: puts the farmer before a building's door, by its number in the log's list of the village."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&GoToBuilding));
	FAutoConsoleCommandWithWorldAndArgs GoToWellCommand(TEXT("CFG.Village.GoToWell"),
		TEXT("Puts the farmer near village N's well."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&GoToWell));
	FAutoConsoleCommandWithWorldAndArgs ViewCommand(TEXT("CFG.Village.View"),
		TEXT("CFG.Village.View [village] [tiles] [pitch] [yaw]: looks at its square from that far. Without a number, back to the farmer."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&View));
	FAutoConsoleCommandWithWorldAndArgs BuyCommand(TEXT("CFG.Village.Buy"),
		TEXT("Taps the nearest village stall like the player would."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Buy));
	FAutoConsoleCommandWithWorldAndArgs TalkCommand(TEXT("CFG.Village.Talk"),
		TEXT("Talks to villager N (0..5) of the home village, walking up to them."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& InArgs, UWorld* InWorld) { Meet(InArgs, InWorld, EStationVerb::Talk); }));
	FAutoConsoleCommandWithWorld PeopleCommand(TEXT("CFG.Village.People"),
		TEXT("Logs who lives in the home village: names, traits, pasts, wants, secrets and ties."),
		FConsoleCommandWithWorldDelegate::CreateStatic(&LogPeople));
	FAutoConsoleCommandWithWorld NewsCommand(TEXT("CFG.Village.News"),
		TEXT("Logs what each villager of the home village knows of the farmer's deeds today, and who told them."),
		FConsoleCommandWithWorldDelegate::CreateStatic(&LogNews));
	FAutoConsoleCommandWithWorldAndArgs StoryCommand(TEXT("CFG.Village.Story"),
		TEXT("Logs the home village's stories. Next begins one or does its step, Next N with answer N."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&TellStory));
	FAutoConsoleCommandWithWorldAndArgs GiftCommand(TEXT("CFG.Village.Gift"),
		TEXT("Gives villager N (0..5) of the home village the first thing carried that makes a gift."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& InArgs, UWorld* InWorld) { Meet(InArgs, InWorld, EStationVerb::Give); }));
	FAutoConsoleCommandWithWorldAndArgs CarryCommand(TEXT("CFG.Village.Carry"),
		TEXT("Puts N of a goods item, a fish or a crop, by its id, into the farmer's hands."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Carry));
	FAutoConsoleCommandWithWorldAndArgs WorkCommand(TEXT("CFG.Village.Work"),
		TEXT("Fells the nearest tree, then tills, plants and waters a tile beside it, through the player's own actions."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Work));
	FAutoConsoleCommandWithWorldAndArgs SetTimeCommand(TEXT("CFG.Village.SetTime"),
		TEXT("Sets the day and the clock hour (6..26). No night runs."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&SetTime));
}

#endif // !UE_BUILD_SHIPPING
