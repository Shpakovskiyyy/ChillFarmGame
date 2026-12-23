#include "Village.h"

#include "DayCycleSubsystem.h"
#include "FarmCalendar.h"
#include "FarmStation.h"
#include "TerrainSettings.h"
#include "TileTerrain.h"
#include "TileWorldSubsystem.h"
#include "VillageBoxes.h"
#include "VillageSchedule.h"
#include "VillageWalk.h"
#include "WeatherSubsystem.h"

#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"


namespace VillagePrivate
{
	const FLinearColor DoorColor(0.16f, 0.09f, 0.05f);

	FLinearColor GetColor(EVillageBuildingKind InKind)
	{
		switch (InKind)
		{
			case EVillageBuildingKind::Well:         return FLinearColor(0.4f, 0.42f, 0.45f);
			case EVillageBuildingKind::Noticeboard:  return FLinearColor(0.45f, 0.28f, 0.12f);
			case EVillageBuildingKind::GeneralStore: return FLinearColor(0.2f, 0.36f, 0.5f);
			case EVillageBuildingKind::Smithy:       return FLinearColor(0.22f, 0.22f, 0.24f);
			case EVillageBuildingKind::FeedStore:    return FLinearColor(0.55f, 0.42f, 0.14f);
			default:                                 return FLinearColor(0.6f, 0.5f, 0.38f);
		}
	}

	// The way a villager looks at their post: out of the shop they stand in front of, or at the well.
	FIntPoint GetLookOffset(const FVillagePlan& InPlan, const FIntPoint& InTile)
	{
		const auto ToWell = InPlan.Centre - InTile;
		if (FMath::Max(FMath::Abs(ToWell.X), FMath::Abs(ToWell.Y)) <= 1) return ToWell;

		for (const auto& Building : InPlan.Buildings)
		{
			if (VillagePosts::GetDoorTile(Building) == InTile) return TileData::GetDirectionOffset(Building.Facing);
		}
		return ToWell;
	}

	// The colour of each villager, in villager order: that of their shop, wool and leaves.
	const FLinearColor VillagerColors[] = {
		FLinearColor(0.2f, 0.36f, 0.5f), FLinearColor(0.75f, 0.6f, 0.2f), FLinearColor(0.12f, 0.12f, 0.14f),
		FLinearColor(0.55f, 0.3f, 0.1f), FLinearColor(0.5f, 0.15f, 0.3f), FLinearColor(0.15f, 0.4f, 0.15f),
	};
	static_assert(UE_ARRAY_COUNT(VillagerColors) == VillagePosts::VillagerCount);

	// How fast the ground moves under the walk animation, as its blend space has it.
	constexpr float WalkAnimationSpeed = 230.f;

	const FVillageBuilding* FindBuildingAt(const FVillagePlan& InPlan, const FIntPoint& InTile)
	{
		return InPlan.Buildings.FindByPredicate([&InTile](const FVillageBuilding& InBuilding) { return InBuilding.Contains(InTile); });
	}

	// The building with walls whose door is before a tile. A stall has nothing to go into.
	const FVillageBuilding* FindBuildingWithDoor(const FVillagePlan& InPlan, const FIntPoint& InTile)
	{
		return InPlan.Buildings.FindByPredicate([&InTile](const FVillageBuilding& InBuilding)
		{
			const auto bHasWalls = InBuilding.Kind != EVillageBuildingKind::Well && InBuilding.Kind != EVillageBuildingKind::Noticeboard
				&& InBuilding.Kind != EVillageBuildingKind::SeedStall;
			return bHasWalls && VillagePosts::GetDoorTile(InBuilding) == InTile;
		});
	}

	double GetGroundZ(const FTileGrid& InGrid, const FVector2D& InLocation)
	{
		if (UTerrainSettings::UseSmoothTerrain()) return TileTerrain::GetSurfaceZ(InGrid, GetDefault<UTerrainSettings>()->Shape, InLocation);

		const auto& Layout = InGrid.GetLayout();
		const auto* Tile = InGrid.FindTile(Layout.WorldToTile(FVector(InLocation, 0.0)));
		return Layout.LevelToZ(Tile ? Tile->Height : 0);
	}

	// Real seconds one clock hour takes, 0 when the clock is stopped.
	float GetSecondsPerHour()
	{
		return UDayCycleSubsystem::GetDayLengthSeconds() / (FarmCalendar::DayEndHour - FarmCalendar::DayStartHour);
	}
}


AVillage::AVillage()
{
	PrimaryActorTick.bCanEverTick = true;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	static ConstructorHelpers::FObjectFinder<USkeletalMesh> Manny(TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple"));
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> Quinn(TEXT("/Game/Characters/Mannequins/Meshes/SKM_Quinn_Simple"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> MannyIdle(TEXT("/Game/Characters/Mannequins/Animations/Manny/MM_Idle"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> QuinnIdle(TEXT("/Game/Characters/Mannequins/Animations/Quinn/MF_Idle"));
	// Both walk in place, so the actor decides how far they get.
	static ConstructorHelpers::FObjectFinder<UAnimSequence> MannyWalk(TEXT("/Game/Characters/Mannequins/Animations/Manny/MM_Walk_Fwd"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> QuinnWalk(TEXT("/Game/Characters/Mannequins/Animations/Quinn/MF_Walk_Fwd"));
	for (int32 Villager = 0; Villager < VillagePosts::VillagerCount; ++Villager)
	{
		// Two figures in turn. Their colours tell them apart further (SpawnPeople).
		const auto bQuinn = Villager % 2 == 1;
		auto* Mesh = CreateDefaultSubobject<USkeletalMeshComponent>(*FString::Printf(TEXT("Villager%d"), Villager));
		Mesh->SetupAttachment(RootComponent);
		Mesh->SetUsingAbsoluteLocation(true);
		Mesh->SetUsingAbsoluteRotation(true);
		Mesh->SetSkeletalMeshAsset(bQuinn ? Quinn.Object : Manny.Object);
		Mesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		Mesh->AnimationData.AnimToPlay = bQuinn ? QuinnIdle.Object : MannyIdle.Object;
		Mesh->AnimationData.bSavedLooping = true;
		Mesh->AnimationData.bSavedPlaying = true;
		// Clicks are taken by the slimmer shape of SpawnPeople: the seller stands right before the stall, which has
		// to stay in reach of the cursor on both sides of them.
		Mesh->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetVisibility(false);
		Villagers.Add(Mesh);
		IdleAnimations.Add(bQuinn ? QuinnIdle.Object : MannyIdle.Object);
		WalkAnimations.Add(bQuinn ? QuinnWalk.Object : MannyWalk.Object);
	}
}

void AVillage::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// The posts change on the hour or with the rain, so a look now and then is enough.
	constexpr float LookSeconds = 0.5f;
	SecondsSinceLook += DeltaSeconds;
	SecondsSinceMove += DeltaSeconds;
	const auto bLook = SecondsSinceLook >= LookSeconds;
	if (bLook)
	{
		UpdateVillagers(SecondsSinceLook);
		SecondsSinceLook = 0.f;
	}

	// Smooth steps matter only where they are seen.
	constexpr double WatchDistance = 8000.0;
	const auto* Controller = GetWorld()->GetFirstPlayerController();
	const APawn* Farmer = Controller ? Controller->GetPawn() : nullptr;
	TOptional<FVector2D> FarmerLocation;
	if (Farmer && FVector::Dist2D(Farmer->GetActorLocation(), GetActorLocation()) < WatchDistance)
	{
		FarmerLocation = FVector2D(Farmer->GetActorLocation());
	}
	if (!bLook && !FarmerLocation.IsSet()) return;

	MoveVillagers(SecondsSinceMove, FarmerLocation);
	SecondsSinceMove = 0.f;
}

void AVillage::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (EndPlayReason == EEndPlayReason::Destroyed)
	{
		if (Stall) Stall->Destroy();
		if (Board) Board->Destroy();
		for (const auto& Person : People) if (Person) Person->Destroy();
	}
	Stall = nullptr;
	Board = nullptr;
	People.Reset();
	Super::EndPlay(EndPlayReason);
}

void AVillage::Build(const FVillagePlan& InPlan, bool bInHome)
{
	const auto* TileWorld = GetWorld() ? GetWorld()->GetSubsystem<UTileWorldSubsystem>() : nullptr;
	if (!TileWorld || !TileWorld->HasTiles() || !Boxes.IsEmpty()) return;

	Plan = InPlan;
	bHome = bInHome;
	const auto& Grid = TileWorld->GetGrid();
	// Without room for a board of its own, it stands where the well would.
	const auto bHasBoard = Plan.Buildings.ContainsByPredicate([](const FVillageBuilding& InBuilding) { return InBuilding.Kind == EVillageBuildingKind::Noticeboard; });
	const auto BoardKind = bHasBoard ? EVillageBuildingKind::Noticeboard : EVillageBuildingKind::Well;
	for (const auto& Building : Plan.Buildings)
	{
		if (Building.Kind == EVillageBuildingKind::SeedStall)
		{
			Stall = SpawnStation(Building, [this](AFarmStation& InStation) { InStation.SetVillageStall(VillageSchedule::GetShopHours(), bHome); });
			continue;
		}
		if (bHome && Building.Kind == BoardKind)
		{
			Board = SpawnStation(Building, [](AFarmStation& InStation) { InStation.SetKind(EFarmStationKind::Noticeboard); });
			continue;
		}

		const auto Placed = VillageBoxes::Place(Building, Grid.GetLayout(), Grid.GetTile(Building.NW).Height);
		AddBox(Placed.Body, VillagePrivate::GetColor(Building.Kind));
		if (Placed.Door.IsSet()) AddBox(Placed.Door.GetValue(), VillagePrivate::DoorColor);
	}
	if (bHome) SpawnPeople();
	UpdateVillagers(0.f);
	MoveVillagers(0.f, {});
}

void AVillage::AddBox(const FVillageBox& InBox, const FLinearColor& InColor)
{
	// The engine cube has its pivot in the middle.
	constexpr double CubeHalfSize = 50.0;
	auto* Box = NewObject<UStaticMeshComponent>(this);
	Box->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Box->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	Box->SetupAttachment(RootComponent);
	Box->SetWorldTransform(FTransform(FRotator(0.0, InBox.Yaw, 0.0), InBox.Centre, InBox.HalfSize / CubeHalfSize));
	if (auto* ShapeMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
	{
		auto* Material = UMaterialInstanceDynamic::Create(ShapeMaterial, this);
		Material->SetVectorParameterValue(TEXT("Color"), InColor);
		Box->SetMaterial(0, Material);
	}
	Box->RegisterComponent();
	Boxes.Add(Box);
}

AFarmStation* AVillage::SpawnStation(const FVillageBuilding& InBuilding, TFunctionRef<void(AFarmStation&)> InSetUp)
{
	const auto& Grid = GetWorld()->GetSubsystem<UTileWorldSubsystem>()->GetGrid();
	const auto& Layout = Grid.GetLayout();
	const auto Level = Grid.GetTile(InBuilding.NW).Height;
	const auto Middle = (Layout.TileCenter(InBuilding.NW, Level) + Layout.TileCenter(InBuilding.GetMax(), Level)) * 0.5;

	// The station's shapes are made for one tile. A little less than the footprint leaves room to walk past.
	constexpr double StallFill = 0.9;
	const FTransform Transform(FRotator(0.0, VillageBoxes::YawOf(InBuilding.Facing), 0.0), Middle, FVector(InBuilding.Size.X * StallFill));
	auto* Station = GetWorld()->SpawnActorDeferred<AFarmStation>(AFarmStation::StaticClass(), Transform, this);
	if (!Station) return nullptr;

	InSetUp(*Station);
	Station->FinishSpawning(Transform);
	return Station;
}

void AVillage::SpawnPeople()
{
	for (int32 Villager = 0; Villager < VillagePosts::VillagerCount; ++Villager)
	{
		auto* Person = GetWorld()->SpawnActorDeferred<AFarmStation>(AFarmStation::StaticClass(), GetActorTransform(), this);
		if (!Person) return;

		Person->SetVillager(Villager);
		Person->FinishSpawning(GetActorTransform());
		// Until they are sent somewhere.
		Person->SetActorEnableCollision(false);
		People.Add(Person);

		// The mannequin's own texture is nearly black, and its tint multiplies it. On white the tint is the colour.
		auto* White = LoadObject<UTexture>(nullptr, TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"));
		auto* Mesh = Villagers[Villager].Get();
		for (int32 Slot = 0; Slot < Mesh->GetNumMaterials(); ++Slot)
		{
			auto* Material = Mesh->CreateDynamicMaterialInstance(Slot);
			if (!Material) continue;

			if (White) Material->SetTextureParameterValue(TEXT("Base Texture"), White);
			Material->SetVectorParameterValue(TEXT("Tint"), VillagePrivate::VillagerColors[Villager]);
			// Metal paint looks dark from above.
			Material->SetScalarParameterValue(TEXT("MetalPaintMetallic"), 0.f);
		}
	}
}

void AVillage::UpdateVillagers(float InSeconds)
{
	const auto* World = GetWorld();
	const auto* TileWorld = World ? World->GetSubsystem<UTileWorldSubsystem>() : nullptr;
	const auto* DayCycle = World ? World->GetSubsystem<UDayCycleSubsystem>() : nullptr;
	if (!TileWorld || !TileWorld->HasTiles() || !DayCycle || Plan.Buildings.IsEmpty()) return;

	const auto* Weather = World->GetSubsystem<UWeatherSubsystem>();
	const auto bRaining = Weather && Weather->HasSeed() && Weather->GetNow().bRaining;
	const auto Hour = FarmCalendar::ToClockHour(DayCycle->GetTimeOfDay01());
	const int32 Day = DayCycle->GetDay();
	const auto SecondsPerHour = VillagePrivate::GetSecondsPerHour();
	const auto ElapsedHours = SecondsPerHour > 0.f ? InSeconds / SecondsPerHour : 0.f;
	const auto bJump = VillageWalk::IsClockJump(LastDay, LastHour, Day, Hour, ElapsedHours);
	LastDay = Day;
	LastHour = Hour;

	States.SetNum(VillagePosts::VillagerCount);
	for (int32 Villager = 0; Villager < States.Num(); ++Villager)
	{
		if (bJump)
		{
			SettleVillager(Villager, VillagePosts::GetPost(Villager, Plan, TileWorld->GetGrid(), Day, Hour, bRaining, VillageSchedule::GetShopHours()));
			continue;
		}
		const auto Goal = ChooseGoal(Villager, Day, Hour, bRaining);
		if (!(States[Villager].Goal == Goal) || IsWayBlocked(Villager)) SendVillager(Villager, Goal);
	}
}

FVillagerPost AVillage::ChooseGoal(int32 InVillager, int32 InDay, float InHour, bool bInRaining) const
{
	const auto& Grid = GetWorld()->GetSubsystem<UTileWorldSubsystem>()->GetGrid();
	const auto Hours = VillageSchedule::GetShopHours();
	const auto IsAtWork = [&](float InAtHour)
	{
		return VillageSchedule::GetPlace(InVillager, InDay, InAtHour, bInRaining, Hours) == VillageSchedule::EVillagerLocation::Work;
	};
	const auto GetPostAt = [&](float InAtHour) { return VillagePosts::GetPost(InVillager, Plan, Grid, InDay, InAtHour, bInRaining, Hours); };

	// Customers wait at an open shop, so to work they leave early enough to be there on time.
	const auto SoonHour = InHour + VillageWalk::MaxLeadHours;
	if (!IsAtWork(InHour) && IsAtWork(SoonHour))
	{
		const auto Work = GetPostAt(SoonHour);
		// Once on the way they do not turn back, and who is early waits at the shop.
		if (States[InVillager].Goal == Work) return Work;

		const auto Lead = VillageWalk::GetLeadHours(States[InVillager].Post.Tile, Work.Tile, Grid.GetLayout().TileSize,
			VillageWalk::GetSpeed(InVillager), VillageWalk::GetDelaySeconds(InVillager), VillagePrivate::GetSecondsPerHour());
		if (IsAtWork(InHour + Lead)) return Work;
	}
	return GetPostAt(InHour);
}

void AVillage::SettleVillager(int32 InVillager, const FVillagerPost& InPost)
{
	auto& State = States[InVillager];
	State.Walk.Place(GetPostLocation(InPost));
	State.Post = InPost;
	State.Goal = InPost;
	State.Yaw = GetPostYaw(InPost);
}

void AVillage::SendVillager(int32 InVillager, const FVillagerPost& InGoal)
{
	auto& State = States[InVillager];
	const auto& Grid = GetWorld()->GetSubsystem<UTileWorldSubsystem>()->GetGrid();
	const auto& Layout = Grid.GetLayout();

	// Whoever is walking already first takes the step they are in, so that they cut no corner.
	const auto bUnderWay = State.Walk.IsWalking() && !State.Walk.IsWaiting();
	auto Start = State.Post.Tile;
	if (bUnderWay)
	{
		Start = Layout.WorldToTile(FVector(State.Walk.GetAhead()[0], 0.0));
		// Halfway through a door they come out again.
		if (const auto* Building = VillagePrivate::FindBuildingAt(Plan, Start)) Start = VillagePosts::GetDoorTile(*Building);
	}

	const auto Route = VillageWalk::FindRoute(Grid, Start, InGoal.Tile);
	if (!Route.bFound)
	{
		SettleVillager(InVillager, InGoal);
		return;
	}

	TArray<FVector2D> Points;
	Points.Reserve(Route.Tiles.Num() + 2);
	Points.Add(FVector2D(Layout.TileCenter(Start)));
	for (const auto& Tile : Route.Tiles) Points.Add(FVector2D(Layout.TileCenter(Tile)));
	if (InGoal.bIndoors) Points.Add(GetPostLocation(InGoal));
	State.Goal = InGoal;
	State.Walk.Start(MoveTemp(Points), bUnderWay ? 0.f : VillageWalk::GetDelaySeconds(InVillager));
}

bool AVillage::IsWayBlocked(int32 InVillager) const
{
	const auto& State = States[InVillager];
	const auto& Grid = GetWorld()->GetSubsystem<UTileWorldSubsystem>()->GetGrid();
	const auto Ahead = State.Walk.GetAhead();
	// The first point is the step they are in, which they finish anyway.
	for (int32 Index = 1; Index < Ahead.Num(); ++Index)
	{
		const auto Tile = Grid.GetLayout().WorldToTile(FVector(Ahead[Index], 0.0));
		// The last points are the goal and what lies behind its door.
		if (Tile == State.Goal.Tile || VillagePrivate::FindBuildingAt(Plan, Tile)) return false;
		if (!VillageWalk::IsFree(Grid, Tile)) return true;
	}
	return false;
}

void AVillage::MoveVillagers(float InSeconds, const TOptional<FVector2D>& InFarmer)
{
	const auto* TileWorld = GetWorld()->GetSubsystem<UTileWorldSubsystem>();
	if (!TileWorld || !TileWorld->HasTiles() || States.IsEmpty()) return;

	const auto& Grid = TileWorld->GetGrid();
	const auto& Layout = Grid.GetLayout();
	Posts.SetNum(States.Num());
	for (int32 Villager = 0; Villager < States.Num(); ++Villager)
	{
		auto& State = States[Villager];
		const auto* Doorway = VillagePrivate::FindBuildingAt(Plan, Layout.WorldToTile(FVector(State.Walk.GetLocation(), 0.0)));
		// Nobody stops for a chat in a doorway, half inside the wall.
		State.Walk.Advance(InSeconds, VillageWalk::GetSpeed(Villager), Doorway ? TOptional<FVector2D>() : InFarmer);

		const auto bWalking = State.Walk.IsWalking();
		if (!bWalking) State.Post = State.Goal;
		const auto bShown = !State.Post.bIndoors || (bWalking && !State.Walk.IsWaiting());
		const auto bStepping = bWalking && !State.Walk.IsWaiting() && !State.Walk.IsMeeting();
		ShowVillager(Villager, bShown, bStepping);

		auto Location = FVector(State.Walk.GetLocation(), 0.0);
		const auto Tile = Layout.WorldToTile(Location);
		Posts[Villager] = bWalking && bShown ? FVillagerPost{ false, Tile } : State.Post;
		if (!bShown) continue;

		// They look where they go, at a farmer who comes near, or out of their shop.
		auto Yaw = GetPostYaw(State.Post);
		if (bStepping)
		{
			Yaw = FVector(State.Walk.GetHeading(), 0.0).Rotation().Yaw;
		}
		else if (InFarmer.IsSet() && FVector2D::Distance(InFarmer.GetValue(), State.Walk.GetLocation()) < VillageWalk::PartDistance)
		{
			Yaw = FVector(InFarmer.GetValue() - State.Walk.GetLocation(), 0.0).Rotation().Yaw;
		}
		constexpr float TurnSpeed = 420.f;
		State.Yaw = FMath::FixedTurn(static_cast<float>(State.Yaw), static_cast<float>(Yaw), TurnSpeed * InSeconds);

		// The smooth surface is costly to look up, so only for those who moved.
		if (!State.GroundLocation.IsSet() || State.GroundLocation.GetValue() != State.Walk.GetLocation())
		{
			State.GroundLocation = State.Walk.GetLocation();
			State.GroundZ = VillagePrivate::GetGroundZ(Grid, State.Walk.GetLocation());
		}
		Location.Z = State.GroundZ;

		// The mannequin's own front is +Y.
		constexpr double MeshYawOffset = -90.0;
		Villagers[Villager]->SetWorldLocationAndRotation(Location, FRotator(0.0, State.Yaw + MeshYawOffset, 0.0));
		if (auto* Person = GetPerson(Villager)) Person->SetActorLocation(Location);
	}
}

void AVillage::ShowVillager(int32 InVillager, bool bInShown, bool bInWalking)
{
	auto& State = States[InVillager];
	auto* Mesh = Villagers[InVillager].Get();
	if (State.bShown != bInShown)
	{
		State.bShown = bInShown;
		Mesh->SetVisibility(bInShown);
		// Nobody to click on indoors.
		if (auto* Person = GetPerson(InVillager)) Person->SetActorEnableCollision(bInShown);
	}

	// Playing an animation starts it over, so only on a change.
	if (State.bWalkAnimation == bInWalking) return;

	State.bWalkAnimation = bInWalking;
	Mesh->PlayAnimation(bInWalking ? WalkAnimations[InVillager] : IdleAnimations[InVillager], true);
	Mesh->SetPlayRate(bInWalking ? VillageWalk::GetSpeed(InVillager) / VillagePrivate::WalkAnimationSpeed : 1.f);
}

FVector2D AVillage::GetPostLocation(const FVillagerPost& InPost) const
{
	const auto& Layout = GetWorld()->GetSubsystem<UTileWorldSubsystem>()->GetGrid().GetLayout();
	const auto* Building = InPost.bIndoors ? VillagePrivate::FindBuildingWithDoor(Plan, InPost.Tile) : nullptr;
	return FVector2D(Layout.TileCenter(Building ? InPost.Tile - TileData::GetDirectionOffset(Building->Facing) : InPost.Tile));
}

double AVillage::GetPostYaw(const FVillagerPost& InPost) const
{
	const auto Look = VillagePrivate::GetLookOffset(Plan, InPost.Tile);
	return FVector(Look.X, Look.Y, 0.0).Rotation().Yaw;
}
