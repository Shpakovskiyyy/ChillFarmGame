// Console commands that set up things to look at in a running game, for pictures without a hand on the mouse:
//
//   CFG.Show.Crops          a field with every crop at every stage in its four front rows and the giant crops behind,
//                           on the nearest level ground, with the farmer in the middle. Replaces what grows there
//   CFG.Show.Things         every thing that can be placed, two tiles apart, with a fenced corner and trees of every age
//   CFG.Show.Build          builds the henhouse and the barn and repairs the bridges
//   CFG.Show.Station Kind   puts the farmer beside the nearest station of a kind (EFarmStationKind: Barn, Bridge, Market...)
//   CFG.Show.BuildAround    builds the barn while the farmer stands on its ground
//   CFG.Show.OldFarm        makes the farm look like one from before full-size stations, with a field behind the stall
//   CFG.Show.House 8        a plain house to walk into, that many tiles wide, on the nearest free ground. Not saved
//   CFG.Show.House in       puts the farmer in its room
//   CFG.Show.House door     puts the farmer before its door
//   CFG.Show.House walk     sends the farmer from there to the room, as a click on its floor does
//   CFG.Show.House where    logs whether the farmer is inside
//   CFG.Show.Mine           takes the farmer down into the mine, from anywhere

#include "AnimalSubsystem.h"
#include "BridgeSubsystem.h"
#include "CraftBook.h"
#include "CropBook.h"
#include "CropSubsystem.h"
#include "CropType.h"
#include "FarmStation.h"
#include "FruitTree.h"
#include "GiantCrop.h"
#include "MineSubsystem.h"
#include "PlaceableSubsystem.h"
#include "PlaceableType.h"
#include "ResourceSubsystem.h"
#include "StationLot.h"
#include "StationPlaces.h"
#include "TerrainSettings.h"
#include "TileMutation.h"
#include "TileReachability.h"
#include "TileTerrain.h"
#include "TileWorldSubsystem.h"
#include "VillageSubsystem.h"
#include "WalkInHouseActor.h"

#include "Blueprint/AIBlueprintHelperLibrary.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

#if !UE_BUILD_SHIPPING

DEFINE_LOG_CATEGORY_STATIC(LogCFGShowcase, Log, All);


namespace ShowcaseDebugPrivate
{
	ACharacter* FindShowcaseCharacter(const UWorld* InWorld)
	{
		const auto* Controller = InWorld ? InWorld->GetFirstPlayerController() : nullptr;
		return Controller ? Cast<ACharacter>(Controller->GetPawn()) : nullptr;
	}

	bool PutShowcaseFarmer(const UTileWorldSubsystem& InTiles, ACharacter& InCharacter, const FIntPoint& InTile, const FIntPoint& InLookAt)
	{
		const auto& Grid = InTiles.GetGrid();
		const auto* Tile = Grid.FindTile(InTile);
		if (!Tile || !TileReachability::IsWalkable(*Tile) || Tile->HasFlag(ETileFlags::Occupied)) return false;

		auto Location = Grid.GetLayout().TileCenter(InTile, Tile->Height);
		if (UTerrainSettings::UseSmoothTerrain()) Location.Z = TileTerrain::GetSurfaceZ(Grid, GetDefault<UTerrainSettings>()->Shape, FVector2D(Location));
		constexpr double ClearanceCm = 5.0;
		Location.Z += InCharacter.GetDefaultHalfHeight() + ClearanceCm;
		const auto Look = InLookAt - InTile;
		return InCharacter.TeleportTo(Location, FVector(Look.X, Look.Y, 0.0).Rotation());
	}

	bool IsLevelGround(const FTileGrid& InGrid, const FIntRect& InArea)
	{
		const auto* First = InGrid.FindTile(InArea.Min);
		if (!First) return false;
		for (int32 Y = InArea.Min.Y; Y < InArea.Max.Y; ++Y)
		{
			for (int32 X = InArea.Min.X; X < InArea.Max.X; ++X)
			{
				const auto* Tile = InGrid.FindTile(FIntPoint(X, Y));
				if (!Tile || Tile->Slope != 0 || Tile->Height != First->Height) return false;
				if (Tile->Type != ETileType::Grass && Tile->Type != ETileType::Dirt && Tile->Type != ETileType::Farmland) return false;
			}
		}
		return true;
	}

	// The north-west corner of the nearest level ground of a size.
	TOptional<FIntPoint> FindLevelGround(const UTileWorldSubsystem& InTiles, const FIntPoint& InAround, const FIntPoint& InSize)
	{
		constexpr int32 SearchTiles = 60;
		TOptional<FIntPoint> Corner;
		for (int32 Y = -SearchTiles; Y <= SearchTiles; ++Y)
		{
			for (int32 X = -SearchTiles; X <= SearchTiles; ++X)
			{
				const auto Candidate = InAround + FIntPoint(X, Y);
				if (Corner.IsSet() && (Corner.GetValue() - InAround).SizeSquared() <= X * X + Y * Y) continue;
				if (IsLevelGround(InTiles.GetGrid(), FIntRect(Candidate, Candidate + InSize))) Corner = Candidate;
			}
		}
		if (!Corner.IsSet()) UE_LOG(LogCFGShowcase, Warning, TEXT("No level ground of %s tiles"), *InSize.ToString());
		return Corner;
	}

	void ShowCrops(UWorld* InWorld)
	{
		auto* Character = FindShowcaseCharacter(InWorld);
		auto* Tiles = InWorld ? InWorld->GetSubsystem<UTileWorldSubsystem>() : nullptr;
		auto* Crops = InWorld ? InWorld->GetSubsystem<UCropSubsystem>() : nullptr;
		auto* Resources = InWorld ? InWorld->GetSubsystem<UResourceSubsystem>() : nullptr;
		if (!Character || !Tiles || !Tiles->HasTiles() || !Crops || !Resources) return;

		// Eleven crops in four rows of stages, a path, then four giants with a tile between them.
		constexpr int32 Width = 15;
		constexpr int32 GiantRow = 5;
		constexpr int32 Depth = GiantRow + 3;
		const auto Corner = FindLevelGround(*Tiles, Tiles->GetLayout().WorldToTile(Character->GetActorLocation()), FIntPoint(Width, Depth));
		if (!Corner.IsSet()) return;

		FTileChangeContext Context;
		Context.Source = ETileMutationSource::Gameplay;
		Context.Step = TEXT("Showcase");
		const auto At = [&Corner](int32 InX, int32 InY) { return Corner.GetValue() + FIntPoint(InX, InY); };
		TArray<FIntPoint> Field;
		for (int32 Y = 0; Y < Depth; ++Y)
		{
			for (int32 X = 0; X < Width; ++X)
			{
				Resources->RemoveResource(At(X, Y), Context);
				Crops->Harvest(At(X, Y));
				if (Y != GiantRow - 1) Field.Add(At(X, Y));
			}
		}
		Tiles->MutateTiles(Field, FTileMutation().SetType(ETileType::Farmland), Context);

		int32 Column = 0;
		int32 Giants = 0;
		int32 Planted = 0;
		for (const UCropType* Type : UCropBook::Get().Crops)
		{
			const auto LastStage = Type->GetLastStage();
			for (int32 Stage = 0; Stage <= LastStage; ++Stage)
			{
				FCropState State;
				State.Stage = static_cast<uint8>(Stage);
				Planted += Crops->RestoreCrop(At(Column + 2, Stage), *Type, State) ? 1 : 0;
			}
			++Column;
			if (!Type->bCanBeGiant) continue;

			for (int32 Part = 0; Part < GiantCrop::NumParts; ++Part)
			{
				FCropState State;
				State.Stage = static_cast<uint8>(LastStage);
				State.GiantPart = static_cast<uint8>(Part + 1);
				Planted += Crops->RestoreCrop(At(Giants * 4 + Part % 3, GiantRow + Part / 3), *Type, State) ? 1 : 0;
			}
			++Giants;
		}
		const auto bMoved = PutShowcaseFarmer(*Tiles, *Character, At(Width / 2, GiantRow - 1), At(Width / 2, 0));
		UE_LOG(LogCFGShowcase, Display, TEXT("%d crops at %s, giants %d, farmer moved %d"), Planted, *Corner->ToString(), Giants, bMoved);
	}

	void ShowThings(UWorld* InWorld)
	{
		auto* Character = FindShowcaseCharacter(InWorld);
		auto* Tiles = InWorld ? InWorld->GetSubsystem<UTileWorldSubsystem>() : nullptr;
		auto* Things = InWorld ? InWorld->GetSubsystem<UPlaceableSubsystem>() : nullptr;
		auto* Resources = InWorld ? InWorld->GetSubsystem<UResourceSubsystem>() : nullptr;
		if (!Character || !Tiles || !Tiles->HasTiles() || !Things || !Resources) return;

		constexpr int32 Columns = 8;
		constexpr int32 Spacing = 2;
		const FIntPoint Size(Columns * Spacing + 1, 13);
		const auto Corner = FindLevelGround(*Tiles, Tiles->GetLayout().WorldToTile(Character->GetActorLocation()), Size);
		if (!Corner.IsSet()) return;

		FTileChangeContext Context;
		Context.Source = ETileMutationSource::Gameplay;
		Context.Step = TEXT("Showcase");
		for (int32 Y = 0; Y < Size.Y; ++Y) for (int32 X = 0; X < Size.X; ++X) Resources->RemoveResource(Corner.GetValue() + FIntPoint(X, Y), Context);

		int32 Placed = 0;
		int32 Missed = 0;
		auto Stand = [&](const UPlaceableType& InType, const FIntPoint& InAt)
		{
			const auto bPlaced = Things->Place(Corner.GetValue() + InAt, InType, Context);
			++(bPlaced ? Placed : Missed);
			return bPlaced;
		};

		// Trees at the back: small, half grown, grown, and with fruit. Then the rest, and the fences in front.
		constexpr int32 FenceRow = 9;
		const UPlaceableType* Fence = nullptr;
		const UPlaceableType* Gate = nullptr;
		int32 Trees = 0;
		int32 Others = 0;
		for (const UItemType* Item : UCraftBook::Get().Items)
		{
			const auto* Type = Cast<UPlaceableType>(Item);
			if (!Type) continue;
			if (Type->Kind == EPlaceableKind::Fence) Fence = Type;
			else if (Type->Kind == EPlaceableKind::Gate) Gate = Type;
			else if (Type->Kind == EPlaceableKind::FruitTree)
			{
				if (Trees > 0) continue;
				for (const auto& Look : { FIntPoint(0, 0), FIntPoint(FruitTree::MatureAge / 2, 0), FIntPoint(FruitTree::MatureAge, 0), FIntPoint(FruitTree::MatureAge, 2) })
				{
					const FIntPoint At(Trees++ * 4, 0);
					if (!Stand(*Type, At)) continue;
					Things->Change(Corner.GetValue() + At, [&Look](FPlacedThing& InOutThing)
					{
						InOutThing.NightsWorked = Look.X;
						InOutThing.Amount = Look.Y;
					});
				}
			}
			else
			{
				const FIntPoint At((Others % Columns) * Spacing, 3 + (Others / Columns) * Spacing);
				++Others;
				if (Stand(*Type, At) && Type->Kind == EPlaceableKind::Campfire) Things->Change(Corner.GetValue() + At, [](FPlacedThing& InOutThing) { InOutThing.Amount = 100000; });
			}
		}
		if (Fence && Gate)
		{
			constexpr int32 Side = 4;
			for (int32 Step = 0; Step < Side; ++Step)
			{
				for (const auto& At : { FIntPoint(Step, 0), FIntPoint(Side - 1, Step), FIntPoint(Step, Side - 1), FIntPoint(0, Step) })
				{
					if (Things->HasThing(Corner.GetValue() + At + FIntPoint(0, FenceRow))) continue;
					Stand(At == FIntPoint(1, Side - 1) ? *Gate : *Fence, At + FIntPoint(0, FenceRow));
				}
			}
		}
		const auto Middle = Corner.GetValue() + FIntPoint(Size.X / 2, FenceRow);
		auto bMoved = false;
		// The trees that were here may still collide this frame, so try along the row.
		for (int32 X = 0; X < Size.X / 2 && !bMoved; ++X)
		{
			for (const auto& At : { Middle + FIntPoint(X, 0), Middle - FIntPoint(X, 0), Middle + FIntPoint(X, 2) })
			{
				bMoved = bMoved || PutShowcaseFarmer(*Tiles, *Character, At, At + FIntPoint(0, -1));
			}
		}
		UE_LOG(LogCFGShowcase, Display, TEXT("%d things at %s, %d did not fit, farmer moved %d"), Placed, *Corner->ToString(), Missed, bMoved);
	}

	void BuildAll(UWorld* InWorld)
	{
		auto* Animals = InWorld ? InWorld->GetSubsystem<UAnimalSubsystem>() : nullptr;
		auto* Bridges = InWorld ? InWorld->GetSubsystem<UBridgeSubsystem>() : nullptr;
		if (!Animals || !Bridges) return;
		Animals->Change([](FAnimalYard& InOutYard)
		{
			InOutYard.bBuilt = InOutYard.bBarnBuilt = true;
			return true;
		});
		int32 Repaired = 0;
		while (Bridges->Repair(Repaired)) ++Repaired;
		UE_LOG(LogCFGShowcase, Display, TEXT("Henhouse and barn built, %d bridges repaired"), Repaired);
	}

	void BuildAroundFarmer(UWorld* InWorld)
	{
		auto* Character = FindShowcaseCharacter(InWorld);
		auto* Animals = InWorld ? InWorld->GetSubsystem<UAnimalSubsystem>() : nullptr;
		const auto* Tiles = InWorld ? InWorld->GetSubsystem<UTileWorldSubsystem>() : nullptr;
		if (!Character || !Animals || !Tiles || Animals->GetYard().BarnTile == FIntPoint::NoneValue) return;

		const auto Size = FarmStations::GetLotSize(EFarmStationKind::Barn);
		const auto Corner = Animals->GetYard().BarnTile;
		const auto Inside = Corner + Size / 2;
		const auto Ground = Tiles->GetLayout().TileCenter(Inside, Tiles->GetGrid().GetTile(Inside).Height);
		const auto Half = Character->GetSimpleCollisionHalfHeight();
		Character->SetActorLocation(Ground + FVector(0.0, 0.0, Half), false, nullptr, ETeleportType::TeleportPhysics);
		Animals->Change([](FAnimalYard& InOutYard) { InOutYard.bBarnBuilt = true; return true; });
		const auto Now = Tiles->GetLayout().WorldToTile(Character->GetActorLocation());
		UE_LOG(LogCFGShowcase, Display, TEXT("Barn built around the farmer: from %s to %s, %d tiles from it"), *Inside.ToString(), *Now.ToString(),
			StationLot::GetDistance(Corner, Size, Now));
	}

	void MakeOldFarm(UWorld* InWorld)
	{
		auto* Tiles = InWorld ? InWorld->GetSubsystem<UTileWorldSubsystem>() : nullptr;
		auto* Places = InWorld ? InWorld->GetSubsystem<UStationPlaces>() : nullptr;
		const auto Stall = Places ? Places->Find(EFarmStationKind::SeedStall) : FIntPoint::NoneValue;
		if (!Tiles || Stall == FIntPoint::NoneValue) return;

		const auto Size = FarmStations::GetLotSize(EFarmStationKind::SeedStall);
		FTileChangeContext Context;
		Context.Source = ETileMutationSource::Gameplay;
		Context.Step = TEXT("OldFarm");
		for (const auto& Tile : StationLot::GetTiles(Stall, Size))
		{
			if (Tile != Stall + StationLot::GetFrontOffset(Size)) Tiles->MutateTile(Tile, FTileMutation().SetFlag(ETileFlags::Occupied, false), Context);
		}
		Tiles->MutateTile(Stall, FTileMutation().SetType(ETileType::Farmland), Context);
		Places->Forget();
		UE_LOG(LogCFGShowcase, Display, TEXT("Old farm: a field at %s behind the stall"), *Stall.ToString());
	}

	void GoToStation(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		auto* Character = FindShowcaseCharacter(InWorld);
		const auto* Tiles = InWorld ? InWorld->GetSubsystem<UTileWorldSubsystem>() : nullptr;
		if (!Character || !Tiles || InArgs.IsEmpty()) return;

		const auto Kind = StaticEnum<EFarmStationKind>()->GetValueByNameString(InArgs[0]);
		const AFarmStation* Nearest = nullptr;
		for (TActorIterator<AFarmStation> It(InWorld); It; ++It)
		{
			if (static_cast<int64>(It->GetKind()) != Kind) continue;
			if (!Nearest || Character->GetSquaredDistanceTo(*It) < Character->GetSquaredDistanceTo(Nearest)) Nearest = *It;
		}
		if (!Nearest)
		{
			UE_LOG(LogCFGShowcase, Warning, TEXT("No station '%s' in this world"), *InArgs[0]);
			return;
		}

		// The nearest free tile around it.
		constexpr int32 FarthestTiles = 8;
		const auto Station = Tiles->GetLayout().WorldToTile(Nearest->GetActorLocation());
		for (int32 Ring = 1; Ring <= FarthestTiles; ++Ring)
		{
			for (int32 Y = -Ring; Y <= Ring; ++Y)
			{
				for (int32 X = -Ring; X <= Ring; ++X)
				{
					if (FMath::Max(FMath::Abs(X), FMath::Abs(Y)) != Ring) continue;
					if (!PutShowcaseFarmer(*Tiles, *Character, Station + FIntPoint(X, Y), Station)) continue;
					UE_LOG(LogCFGShowcase, Display, TEXT("Farmer beside the %s at %s"), *InArgs[0], *Station.ToString());
					return;
				}
			}
		}
		UE_LOG(LogCFGShowcase, Warning, TEXT("No room beside the %s at %s"), *InArgs[0], *Station.ToString());
	}

	// Nothing built, tilled or growing on it.
	bool IsFreeGround(const FTileGrid& InGrid, const UVillageSubsystem* InVillages, const FIntRect& InArea)
	{
		if (!IsLevelGround(InGrid, InArea)) return false;
		for (int32 Y = InArea.Min.Y; Y < InArea.Max.Y; ++Y)
		{
			for (int32 X = InArea.Min.X; X < InArea.Max.X; ++X)
			{
				const auto& Tile = InGrid.GetTile(FIntPoint(X, Y));
				if (Tile.HasFlag(ETileFlags::Occupied) || Tile.Type == ETileType::Farmland) return false;
				if (InVillages && InVillages->FindBuilding(FIntPoint(X, Y))) return false;
			}
		}
		return true;
	}

	void ShowHouse(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		auto* Character = FindShowcaseCharacter(InWorld);
		const auto* Tiles = InWorld ? InWorld->GetSubsystem<UTileWorldSubsystem>() : nullptr;
		if (!Character || !Tiles || !Tiles->HasTiles()) return;

		AWalkInHouse* House = nullptr;
		for (TActorIterator<AWalkInHouse> It(InWorld); It; ++It) House = *It;
		const auto PutAt = [Character](const FVector& InFeet, const AWalkInHouse& InHouse, bool bInOut)
		{
			constexpr double ClearanceCm = 5.0;
			if (Character->GetController()) Character->GetController()->StopMovement();
			const auto Look = bInOut ? InHouse.GetActorLocation() - InFeet : InHouse.GetDoorSpot() - InFeet;
			const auto bMoved = Character->TeleportTo(InFeet + FVector(0.0, 0.0, Character->GetDefaultHalfHeight() + ClearanceCm), FRotator(0.0, Look.Rotation().Yaw, 0.0));
			UE_LOG(LogCFGShowcase, Display, TEXT("Farmer %s the house: %s"), bInOut ? TEXT("before") : TEXT("in"), bMoved ? TEXT("done") : TEXT("no room"));
		};
		if (!InArgs.IsEmpty() && InArgs[0] == TEXT("in"))
		{
			if (House) PutAt(House->GetRoomSpot(), *House, false);
			return;
		}
		if (!InArgs.IsEmpty() && InArgs[0] == TEXT("door"))
		{
			if (House) PutAt(House->GetDoorSpot(), *House, true);
			return;
		}
		if (!InArgs.IsEmpty() && InArgs[0] == TEXT("walk"))
		{
			if (House && Character->GetController()) UAIBlueprintHelperLibrary::SimpleMoveToLocation(Character->GetController(), House->GetRoomSpot());
			return;
		}
		if (!InArgs.IsEmpty() && InArgs[0] == TEXT("where"))
		{
			if (!House) return;
			const auto Feet = Character->GetActorLocation() - FVector(0.0, 0.0, Character->GetDefaultHalfHeight());
			UE_LOG(LogCFGShowcase, Display, TEXT("Farmer is %s the house, %.0f cm from the middle of the room"),
				House->IsFarmerInside(Feet) ? TEXT("inside") : TEXT("outside"), FVector::Dist2D(Feet, House->GetRoomSpot()));
			return;
		}

		constexpr int32 DefaultTiles = 8;
		constexpr int32 MinTiles = 6;
		constexpr int32 MaxTiles = 12;
		const auto Side = InArgs.IsEmpty() ? DefaultTiles : FMath::Clamp(FCString::Atoi(*InArgs[0]), MinTiles, MaxTiles);
		if (House) House->Destroy();

		// A tile around it and room before the door, which faces south.
		constexpr int32 Margin = 1;
		constexpr int32 FrontTiles = 3;
		constexpr int32 SearchTiles = 250;
		const FIntPoint Area(Side + 2 * Margin, Side + Margin + FrontTiles);
		const auto Around = Tiles->GetLayout().WorldToTile(Character->GetActorLocation());
		TOptional<FIntPoint> Corner;
		for (int32 Y = -SearchTiles; Y <= SearchTiles; ++Y)
		{
			for (int32 X = -SearchTiles; X <= SearchTiles; ++X)
			{
				const auto Candidate = Around + FIntPoint(X, Y);
				if (Corner.IsSet() && (Corner.GetValue() - Around).SizeSquared() <= X * X + Y * Y) continue;
				if (IsFreeGround(Tiles->GetGrid(), InWorld->GetSubsystem<UVillageSubsystem>(), FIntRect(Candidate, Candidate + Area))) Corner = Candidate;
			}
		}
		if (!Corner.IsSet())
		{
			UE_LOG(LogCFGShowcase, Warning, TEXT("No free ground of %s tiles for a house"), *Area.ToString());
			return;
		}

		const auto& Layout = Tiles->GetLayout();
		const auto NW = Corner.GetValue() + FIntPoint(Margin, Margin);
		const auto Level = Tiles->GetGrid().GetTile(NW).Height;
		const auto Middle = (Layout.TileCenter(NW, Level) + Layout.TileCenter(NW + FIntPoint(Side - 1, Side - 1), Level)) / 2.0;
		House = InWorld->SpawnActor<AWalkInHouse>(Middle, FRotator::ZeroRotator);
		if (!House) return;
		House->Build(Side, Layout.TileSize);
		UE_LOG(LogCFGShowcase, Display, TEXT("House of %d tiles at %s"), Side, *NW.ToString());
		PutAt(House->GetDoorSpot(), *House, true);
	}

	void ShowMine(UWorld* InWorld)
	{
		auto* Character = FindShowcaseCharacter(InWorld);
		auto* Mine = InWorld ? InWorld->GetSubsystem<UMineSubsystem>() : nullptr;
		if (!Character || !Mine) return;
		const auto bEntered = Mine->Enter(*Character, Character->GetActorLocation());
		UE_LOG(LogCFGShowcase, Display, TEXT("Into the mine: %s"), bEntered ? TEXT("done") : TEXT("not done"));
	}

	FAutoConsoleCommandWithWorld CropsCommand(TEXT("CFG.Show.Crops"), TEXT("Lays out a field with every crop at every stage and the giant ones."),
		FConsoleCommandWithWorldDelegate::CreateStatic(&ShowCrops));
	FAutoConsoleCommandWithWorld ThingsCommand(TEXT("CFG.Show.Things"), TEXT("Stands every thing that can be placed on level ground."),
		FConsoleCommandWithWorldDelegate::CreateStatic(&ShowThings));
	FAutoConsoleCommandWithWorld BuildCommand(TEXT("CFG.Show.Build"), TEXT("Builds the henhouse and the barn and repairs the bridges."),
		FConsoleCommandWithWorldDelegate::CreateStatic(&BuildAll));
	FAutoConsoleCommandWithWorld BuildAroundCommand(TEXT("CFG.Show.BuildAround"), TEXT("Builds the barn while the farmer stands on its ground."),
		FConsoleCommandWithWorldDelegate::CreateStatic(&BuildAroundFarmer));
	FAutoConsoleCommandWithWorld OldFarmCommand(TEXT("CFG.Show.OldFarm"), TEXT("Forgets where the stations stand and puts a field behind the stall. Save and load to see where they go."),
		FConsoleCommandWithWorldDelegate::CreateStatic(&MakeOldFarm));
	FAutoConsoleCommandWithWorldAndArgs StationCommand(TEXT("CFG.Show.Station"), TEXT("Kind: puts the farmer beside the nearest station of that kind (Barn, Bridge, Market...)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&GoToStation));
	FAutoConsoleCommandWithWorldAndArgs HouseCommand(TEXT("CFG.Show.House"), TEXT("Tiles: stands a plain house to walk into on the nearest free ground (default 8). in: puts the farmer in its room."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&ShowHouse));
	FAutoConsoleCommandWithWorld MineShowCommand(TEXT("CFG.Show.Mine"), TEXT("Takes the farmer down into the mine."),
		FConsoleCommandWithWorldDelegate::CreateStatic(&ShowMine));
}

#endif // !UE_BUILD_SHIPPING
