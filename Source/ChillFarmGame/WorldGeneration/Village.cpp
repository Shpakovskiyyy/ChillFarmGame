#include "Village.h"

#include "CropType.h"
#include "DayCycleSubsystem.h"
#include "FarmCalendar.h"
#include "FarmModels.h"
#include "FarmStation.h"
#include "FarmerComponent.h"
#include "FenceShape.h"
#include "PlaceableShapes.h"
#include "TerrainSettings.h"
#include "TileTerrain.h"
#include "TileWorldSubsystem.h"
#include "VillageBoxes.h"
#include "VillageChat.h"
#include "VillageGardens.h"
#include "VillageJobs.h"
#include "VillageLifeSubsystem.h"
#include "VillageModels.h"
#include "VillageSchedule.h"
#include "VillageStage.h"
#include "VillageStation.h"
#include "VillageStories.h"
#include "VillageWalk.h"
#include "WeatherSubsystem.h"
#include "WorldFillSettings.h"

#include "Animation/AnimSequence.h"
#include "Components/InstancedStaticMeshComponent.h"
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


// Verbose: every word villagers say to each other and to the farmer.
DEFINE_LOG_CATEGORY_STATIC(LogCFGVillage, Log, All);

namespace VillagePrivate
{
	// How near the farmer has to be for villagers to start talking.
	constexpr double HearDistance = 1800.0;
	// Two who stand around the well or on both sides of a door can chat, and so can two whose ways cross.
	constexpr double ChatDistance = 300.0;
	constexpr double CallDistance = 500.0;
	// Two chats side by side cannot be told apart.
	constexpr double TalkGap = 700.0;
	// More at once than this cannot be read. A town's square is wider.
	constexpr int32 MaxTalks = 2;
	constexpr int32 MaxTownTalks = 4;
	// Ways are searched for so many villagers in one look at most: a whole town leaves work on the same hour.
	constexpr int32 MaxSentPerLook = 6;
	constexpr int32 MaxRecentLines = 40;
	constexpr double PairRestSeconds = 60.0;
	constexpr double RestSeconds = 10.0;
	constexpr double CallRestSeconds = 5.0;
	// After the farmer spoke to them.
	constexpr double FarmerRestSeconds = 12.0;

	FIntPoint MakePair(int32 InVillager, int32 InOther)
	{
		return FIntPoint(FMath::Min(InVillager, InOther), FMath::Max(InVillager, InOther));
	}

	double GetYaw(const FVector2D& InFrom, const FVector2D& InTo)
	{
		return FVector(InTo - InFrom, 0.0).Rotation().Yaw;
	}

	// Fences and gardens are small, so they stop being drawn where they are hardly seen.
	constexpr int32 YardDrawDistance = 6000;

	const FLinearColor DoorColor(0.16f, 0.09f, 0.05f);
	const FLinearColor ChimneyColor(0.35f, 0.16f, 0.12f);

	FLinearColor GetColor(EVillageBuildingKind InKind)
	{
		switch (InKind)
		{
			case EVillageBuildingKind::Well:         return FLinearColor(0.4f, 0.42f, 0.45f);
			case EVillageBuildingKind::Noticeboard:  return FLinearColor(0.45f, 0.28f, 0.12f);
			case EVillageBuildingKind::GeneralStore: return FLinearColor(0.2f, 0.36f, 0.5f);
			case EVillageBuildingKind::Smithy:       return FLinearColor(0.22f, 0.22f, 0.24f);
			case EVillageBuildingKind::FeedStore:    return FLinearColor(0.55f, 0.42f, 0.14f);
			case EVillageBuildingKind::Inn:          return FLinearColor(0.5f, 0.24f, 0.14f);
			case EVillageBuildingKind::Bakery:       return FLinearColor(0.62f, 0.44f, 0.24f);
			case EVillageBuildingKind::TownHall:     return FLinearColor(0.42f, 0.4f, 0.46f);
			case EVillageBuildingKind::Chapel:       return FLinearColor(0.62f, 0.6f, 0.55f);
			case EVillageBuildingKind::Carpenter:    return FLinearColor(0.4f, 0.27f, 0.15f);
			case EVillageBuildingKind::Weaver:       return FLinearColor(0.38f, 0.22f, 0.36f);
			case EVillageBuildingKind::Clinic:       return FLinearColor(0.35f, 0.48f, 0.42f);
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

	// How fast the ground moves under the walk animation, as its blend space has it.
	constexpr float WalkAnimationSpeed = 230.f;
	constexpr float RunAnimationSpeed = 500.f;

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
				&& InBuilding.Kind != EVillageBuildingKind::SeedStall && InBuilding.Kind != EVillageBuildingKind::MarketStall;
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

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Oak(TEXT("/Game/ChillFarmGame/World/Trees/SM_AncientOak"));
	TreeMesh = Oak.Object;

	static ConstructorHelpers::FObjectFinder<USkeletalMesh> Manny(TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple"));
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> Quinn(TEXT("/Game/Characters/Mannequins/Meshes/SKM_Quinn_Simple"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> MannyIdle(TEXT("/Game/Characters/Mannequins/Animations/Manny/MM_Idle"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> QuinnIdle(TEXT("/Game/Characters/Mannequins/Animations/Quinn/MF_Idle"));
	// Both walk in place, so the actor decides how far they get.
	static ConstructorHelpers::FObjectFinder<UAnimSequence> MannyWalk(TEXT("/Game/Characters/Mannequins/Animations/Manny/MM_Walk_Fwd"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> QuinnWalk(TEXT("/Game/Characters/Mannequins/Animations/Quinn/MF_Walk_Fwd"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> MannyRun(TEXT("/Game/Characters/Mannequins/Animations/Manny/MM_Run_Fwd"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> QuinnRun(TEXT("/Game/Characters/Mannequins/Animations/Quinn/MF_Run_Fwd"));
	for (int32 Villager = 0; Villager < VillageSchedule::VillagerCount; ++Villager)
	{
		// Two figures in turn. Their colours tell them apart further (SpawnPeople).
		const auto bQuinn = Villager % 2 == 1;
		auto* Mesh = CreateDefaultSubobject<USkeletalMeshComponent>(*FString::Printf(TEXT("Villager%d"), Villager));
		Mesh->SetSkeletalMeshAsset(bQuinn ? Quinn.Object : Manny.Object);
		SetUpVillager(*Mesh, bQuinn ? QuinnIdle.Object : MannyIdle.Object);
		Villagers.Add(Mesh);
		IdleAnimations.Add(bQuinn ? QuinnIdle.Object : MannyIdle.Object);
		WalkAnimations.Add(bQuinn ? QuinnWalk.Object : MannyWalk.Object);
		RunAnimations.Add(bQuinn ? QuinnRun.Object : MannyRun.Object);
	}
}

void AVillage::SetUpVillager(USkeletalMeshComponent& InMesh, UAnimSequence* InIdle)
{
	InMesh.SetupAttachment(RootComponent);
	InMesh.SetUsingAbsoluteLocation(true);
	InMesh.SetUsingAbsoluteRotation(true);
	InMesh.SetAnimationMode(EAnimationMode::AnimationSingleNode);
	InMesh.AnimationData.AnimToPlay = InIdle;
	InMesh.AnimationData.bSavedLooping = true;
	InMesh.AnimationData.bSavedPlaying = true;
	InMesh.VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
	// Clicks are taken by the slimmer shape of SpawnPeople: the seller stands right before the stall, which has
	// to stay in reach of the cursor on both sides of them.
	InMesh.SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	InMesh.SetCanEverAffectNavigation(false);
	InMesh.SetVisibility(false);
}

void AVillage::AddVillagers(int32 InCount)
{
	for (int32 Villager = Villagers.Num(); Villager < InCount; ++Villager)
	{
		// The same two figures in turn.
		const int32 Like = Villager % 2;
		auto* Mesh = NewObject<USkeletalMeshComponent>(this);
		Mesh->SetSkeletalMeshAsset(Villagers[Like]->GetSkeletalMeshAsset());
		SetUpVillager(*Mesh, IdleAnimations[Like]);
		Mesh->RegisterComponent();
		Villagers.Add(Mesh);
		// An array may not grow by one of its own elements.
		for (auto* Animations : { &IdleAnimations, &WalkAnimations, &RunAnimations })
		{
			const auto Animation = (*Animations)[Like];
			Animations->Add(Animation);
		}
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
		OpenStage();
		UpdateVillagers(SecondsSinceLook);
		SecondsSinceLook = 0.f;
	}
	AdvanceTalks(DeltaSeconds);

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

	if (bLook && FarmerLocation.IsSet()) StartTalks(FarmerLocation.GetValue());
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

		const auto Level = Grid.GetTile(Building.NW).Height;
		if (auto* Model = FarmModels::Find(VillageModels::GetLook(Building, Grid.GetLayout().TileSize).Name))
		{
			AddMesh(Model, VillageModels::GetTransform(Building, Grid.GetLayout(), Level));
			continue;
		}

		// Boxes stand in for a missing model.
		const auto Placed = VillageBoxes::Place(Building, Grid.GetLayout(), Level);
		AddBox(Placed.Body, VillagePrivate::GetColor(Building.Kind));
		if (Placed.Door.IsSet()) AddBox(Placed.Door.GetValue(), VillagePrivate::DoorColor);
		if (Placed.Chimney.IsSet()) AddBox(Placed.Chimney.GetValue(), VillagePrivate::ChimneyColor);
	}
	AddFences();
	AddTree();
	AddVillagers(VillagePosts::GetVillagerCount(Plan));
	if (bHome) SpawnPeople();
	Spots = VillagePosts::FindSpots(Plan, Grid);
	UpdateVillagers(0.f);
	MoveVillagers(0.f, {});
}

UStaticMeshComponent* AVillage::AddMesh(UStaticMesh* InMesh, const FTransform& InTransform)
{
	auto* Component = NewObject<UStaticMeshComponent>(this);
	Component->SetStaticMesh(InMesh);
	Component->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	Component->SetupAttachment(RootComponent);
	Component->SetWorldTransform(InTransform);
	Component->RegisterComponent();
	Boxes.Add(Component);
	return Component;
}

void AVillage::AddBox(const FVillageBox& InBox, const FLinearColor& InColor)
{
	// The engine cube has its pivot in the middle.
	constexpr double CubeHalfSize = 50.0;
	auto* Box = AddMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")),
		FTransform(FRotator(0.0, InBox.Yaw, 0.0), InBox.Centre, InBox.HalfSize / CubeHalfSize));
	if (auto* ShapeMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
	{
		auto* Material = UMaterialInstanceDynamic::Create(ShapeMaterial, this);
		Material->SetVectorParameterValue(TEXT("Color"), InColor);
		Box->SetMaterial(0, Material);
	}
}

void AVillage::AddFences()
{
	const auto& Grid = GetWorld()->GetSubsystem<UTileWorldSubsystem>()->GetGrid();
	// They join along level ground only.
	TMap<uint8, TSet<FIntPoint>> Levels;
	for (const auto& Tile : Plan.Fences) Levels.FindOrAdd(Grid.GetTile(Tile).Height).Add(Tile);

	TMap<FString, TArray<FTransform>> Pieces;
	for (const auto& Level : Levels)
	{
		for (const auto& Tile : Level.Value)
		{
			const auto Mask = FenceShape::GetMask(Tile, Level.Value);
			const FTransform Ground(FRotator(0.0, FenceShape::GetYaw(Mask), 0.0), Grid.GetLayout().TileCenter(Tile, Level.Key));
			for (const auto& Shape : PlaceableShapes::GetFence(Mask))
			{
				Pieces.FindOrAdd(Shape.Mesh).Add(FTransform(FRotator(0.0, Shape.Yaw, 0.0), Shape.Location, Shape.Scale) * Ground);
			}
		}
	}

	for (const auto& Piece : Pieces)
	{
		auto* Component = NewObject<UInstancedStaticMeshComponent>(this);
		Component->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, *Piece.Key));
		Component->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
		Component->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
		Component->SetCullDistances(0, VillagePrivate::YardDrawDistance);
		Component->SetupAttachment(RootComponent);
		Component->RegisterComponent();
		Component->AddInstances(Piece.Value, false, true);
		Fences.Add(Component);
	}
}

void AVillage::AddTree()
{
	if (Plan.Tree == FIntPoint::NoneValue || !TreeMesh) return;

	const auto& Grid = GetWorld()->GetSubsystem<UTileWorldSubsystem>()->GetGrid();
	const auto Foot = Grid.GetLayout().TileCenter(Plan.Tree, Grid.GetTile(Plan.Tree).Height);
	AddMesh(TreeMesh, FTransform(Foot - FVector(0.0, 0.0, TreeMesh->GetBoundingBox().Min.Z)));
}

void AVillage::PlantGardens(int32 InDay)
{
	for (const auto& Garden : Gardens) if (Garden.Value) Garden.Value->ClearInstances();
	if (Plan.Gardens.IsEmpty()) return;

	const auto& Grid = GetWorld()->GetSubsystem<UTileWorldSubsystem>()->GetGrid();
	for (const auto& Crop : VillageGardens::Plant(Plan.Gardens, InDay, PlanSeed.Get(0)))
	{
		const auto& Model = Crop.Type->Stages[Crop.Stage].Model;
		auto* Mesh = UCropType::HasModel(Model) ? Model.LoadSynchronous() : nullptr;
		if (!Mesh) continue;

		auto& Component = Gardens.FindOrAdd(Mesh);
		if (!Component)
		{
			Component = NewObject<UInstancedStaticMeshComponent>(this);
			Component->SetStaticMesh(Mesh);
			// How much the wind moves it, as ACropVisuals has it.
			Component->NumCustomDataFloats = 1;
			Component->SetWorldPositionOffsetDisableDistance(FMath::RoundToInt32(GetDefault<UWorldFillSettings>()->ResourceSwayDistance));
			Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Component->SetCanEverAffectNavigation(false);
			Component->SetCullDistances(0, VillagePrivate::YardDrawDistance);
			Component->SetupAttachment(RootComponent);
			Component->RegisterComponent();
		}
		// On the ground in the middle of the tile, whatever the mesh's pivot.
		const auto Bounds = Mesh->GetBoundingBox();
		const FVector Offset(-Bounds.GetCenter().X, -Bounds.GetCenter().Y, -Bounds.Min.Z);
		const int32 Index = Component->AddInstance(FTransform(Grid.GetLayout().TileCenter(Crop.Tile, Grid.GetTile(Crop.Tile).Height) + Offset), true);
		Component->SetCustomDataValue(Index, 0, Crop.Type->GetWindResponse(Crop.Stage));
	}
}

AFarmStation* AVillage::SpawnStation(const FVillageBuilding& InBuilding, TFunctionRef<void(AFarmStation&)> InSetUp)
{
	const auto& Grid = GetWorld()->GetSubsystem<UTileWorldSubsystem>()->GetGrid();
	const auto& Layout = Grid.GetLayout();
	const auto Level = Grid.GetTile(InBuilding.NW).Height;
	const auto Middle = (Layout.TileCenter(InBuilding.NW, Level) + Layout.TileCenter(InBuilding.GetMax(), Level)) * 0.5;

	// The station's shapes are made for one tile. A little less than the footprint leaves room to walk past.
	constexpr double StallFill = 0.9;
	const FTransform Transform(FRotator(0.0, VillageBoxes::YawOf(InBuilding.Facing), 0.0), Middle, FVector(InBuilding.Size.GetMin() * StallFill));
	auto* Station = GetWorld()->SpawnActorDeferred<AFarmStation>(AFarmStation::StaticClass(), Transform, this);
	if (!Station) return nullptr;

	InSetUp(*Station);
	Station->FinishSpawning(Transform);
	return Station;
}

void AVillage::SpawnPeople()
{
	for (int32 Villager = 0; Villager < VillagePosts::GetVillagerCount(Plan); ++Villager)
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
			Material->SetVectorParameterValue(TEXT("Tint"), VillageJobs::Get(Villager).Color);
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
	const auto bNewPlans = PlanDay(Day);
	const auto bJump = bNewPlans || VillageWalk::IsClockJump(LastDay, LastHour, Day, Hour, ElapsedHours);
	if (bJump)
	{
		Talks.Reset();
		if (Stage) Stage->StopScene();
	}
	LastDay = Day;
	LastHour = Hour;

	States.SetNum(VillagePosts::GetVillagerCount(Plan));
	int32 Sent = 0;
	for (int32 Villager = 0; Villager < States.Num(); ++Villager)
	{
		if (bJump)
		{
			SettleVillager(Villager, GetPlannedPost(Villager, Hour, bRaining));
			continue;
		}
		if (States[Villager].bDirected) continue;
		const auto Goal = ChooseGoal(Villager, Day, Hour, bRaining);
		if (States[Villager].Goal == Goal && !IsWayBlocked(Villager)) continue;
		// The others go with the next look.
		if (Sent++ >= VillagePrivate::MaxSentPerLook) break;
		SendVillager(Villager, Goal);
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
	const auto GetPostAt = [&](float InAtHour) { return GetPlannedPost(InVillager, InAtHour, bInRaining); };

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
		const auto* Talk = FindTalk(Villager);
		const auto bChatting = Talk && !Talk->IsCall();
		// Nobody stops for a chat in a doorway, half inside the wall.
		if (!bChatting) State.Walk.Advance(InSeconds, GetPace(Villager), Doorway || State.bDirected ? TOptional<FVector2D>() : InFarmer);
		State.NudgeSeconds = FMath::Max(0.f, State.NudgeSeconds - InSeconds);

		const auto bWalking = State.Walk.IsWalking();
		if (!bWalking) State.Post = State.Goal;
		const auto bOutside = !State.Post.bIndoors || (bWalking && !State.Walk.IsWaiting());
		const auto bShown = bOutside && !(IsKeptFree && IsKeptFree(State.Walk.GetLocation()));
		const auto bStepping = bWalking && !bChatting && !State.Walk.IsWaiting() && !State.Walk.IsMeeting();
		ShowVillager(Villager, bShown, bStepping);

		auto Location = FVector(State.Walk.GetLocation(), 0.0);
		const auto Tile = Layout.WorldToTile(Location);
		Posts[Villager] = bWalking && bShown ? FVillagerPost{ false, Tile } : State.Post;
		if (!bShown) continue;

		// They look where they go, at whom they talk to, at a farmer who comes near, at a friend, or out of their shop.
		const auto FarmerDistance = InFarmer.IsSet() ? FVector2D::Distance(InFarmer.GetValue(), State.Walk.GetLocation()) : MAX_dbl;
		const auto bToFarmer = FarmerDistance < (Talk ? VillagePrivate::CallDistance * 1.5 : VillageWalk::PartDistance);
		const int32 Companion = GetCompanion(Villager);
		auto Yaw = GetPostYaw(State.Post);
		if (bStepping)
		{
			Yaw = FVector(State.Walk.GetHeading(), 0.0).Rotation().Yaw;
		}
		else if (State.LookAt.IsSet())
		{
			Yaw = VillagePrivate::GetYaw(State.Walk.GetLocation(), State.LookAt.GetValue());
		}
		else if (Companion != INDEX_NONE && (bChatting || !bToFarmer))
		{
			Yaw = VillagePrivate::GetYaw(State.Walk.GetLocation(), States[Companion].Walk.GetLocation());
		}
		else if (bToFarmer)
		{
			Yaw = VillagePrivate::GetYaw(State.Walk.GetLocation(), InFarmer.GetValue());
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
		Villagers[Villager]->SetWorldLocationAndRotation(Location, FRotator(0.0, State.Yaw + MeshYawOffset, GetLean(State.NudgeSeconds)));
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
	const auto bRunning = bInWalking && State.bRun;
	if (State.bWalkAnimation == bInWalking && State.bRunAnimation == bRunning) return;

	State.bWalkAnimation = bInWalking;
	State.bRunAnimation = bRunning;
	if (bRunning)
	{
		Mesh->PlayAnimation(RunAnimations[InVillager], true);
		Mesh->SetPlayRate(GetPace(InVillager) / VillagePrivate::RunAnimationSpeed);
		return;
	}
	Mesh->PlayAnimation(bInWalking ? WalkAnimations[InVillager] : IdleAnimations[InVillager], true);
	Mesh->SetPlayRate(bInWalking ? GetPace(InVillager) / VillagePrivate::WalkAnimationSpeed : 1.f);
}

FVector2D AVillage::GetPostLocation(const FVillagerPost& InPost) const
{
	const auto& Layout = GetWorld()->GetSubsystem<UTileWorldSubsystem>()->GetGrid().GetLayout();
	const auto* Building = InPost.bIndoors ? VillagePrivate::FindBuildingWithDoor(Plan, InPost.Tile) : nullptr;
	return FVector2D(Layout.TileCenter(Building ? InPost.Tile - TileData::GetDirectionOffset(Building->Facing) : InPost.Tile));
}

double AVillage::GetPostYaw(const FVillagerPost& InPost) const
{
	const auto IsHere = [&InPost](const FVillageSpot& InSpot) { return InSpot.Tile == InPost.Tile; };
	const auto* Spot = Spots.Water.FindByPredicate(IsHere);
	if (!Spot) Spot = Spots.Stroll.FindByPredicate(IsHere);
	const auto Look = Spot ? Spot->Look : VillagePrivate::GetLookOffset(Plan, InPost.Tile);
	return FVector(Look.X, Look.Y, 0.0).Rotation().Yaw;
}

bool AVillage::PlanDay(int32 InDay)
{
	const auto* World = GetWorld();
	const auto* Weather = World ? World->GetSubsystem<UWeatherSubsystem>() : nullptr;
	const int32 WorldSeed = Weather && Weather->HasSeed() ? Weather->GetSeed() : 0;
	// Every village has people and plans of its own. The home village has those the farmer knows.
	const int32 Seed = bHome ? WorldSeed : static_cast<int32>(HashCombine(GetTypeHash(WorldSeed), GetTypeHash(Plan.Centre)));
	if (PlanSeed == Seed && Today.Day == InDay) return false;

	PlanSeed = Seed;
	const auto* Life = bHome ? World->GetSubsystem<UVillageLifeSubsystem>() : nullptr;
	Folk = Life ? VillageStories::GetPeople(Seed, Life->GetLife().Stories, VillagePosts::GetVillagerCount(Plan)) : VillagePeople::Make(Seed, VillagePosts::GetVillagerCount(Plan));
	Today = VillageDays::Make(Folk, Seed, InDay);
	PlantGardens(InDay);
	return true;
}

FVillagerPost AVillage::GetPlannedPost(int32 InVillager, float InHour, bool bInRaining) const
{
	const auto& Grid = GetWorld()->GetSubsystem<UTileWorldSubsystem>()->GetGrid();
	return VillagePosts::GetPlannedPost(InVillager, Plan, Grid, Today, Spots, InHour, bInRaining, VillageSchedule::GetShopHours());
}

const AVillage::FVillageTalk* AVillage::FindTalk(int32 InVillager) const
{
	return Talks.FindByPredicate([InVillager](const FVillageTalk& InTalk) { return InTalk.Has(InVillager); });
}

int32 AVillage::GetCompanion(int32 InVillager) const
{
	if (const auto* Talk = FindTalk(InVillager)) return Talk->First == InVillager ? Talk->Second : Talk->First;

	const auto* Outing = Today.Find(InVillager, LastHour);
	const auto bWithSomebody = Outing && (Outing->Activity == EVillageActivity::Friend || Outing->Activity == EVillageActivity::Visit);
	if (!bWithSomebody || !States.IsValidIndex(Outing->With)) return INDEX_NONE;
	const auto& Friend = States[Outing->With];
	const auto Distance = FVector2D::Distance(Friend.Walk.GetLocation(), States[InVillager].Walk.GetLocation());
	return Friend.bShown && Distance < VillagePrivate::ChatDistance * 2.0 ? Outing->With : INDEX_NONE;
}

TArray<FVillageSpeech> AVillage::GetSpeeches() const
{
	TArray<FVillageSpeech> Speeches;
	for (const auto& Talk : Talks) if (!Talk.Speeches.IsEmpty()) Speeches.Add(Talk.Speeches[0]);
	if (Stage && Stage->GetSpeech().IsSet())
	{
		const auto& Speech = Stage->GetSpeech().GetValue();
		Speeches.Add({ Speech.Villager, Speech.Text, Speech.SecondsLeft });
	}
	return Speeches;
}

FVector AVillage::GetHeadLocation(int32 InVillager) const
{
	constexpr double OverHead = 195.0;
	return Villagers.IsValidIndex(InVillager) ? Villagers[InVillager]->GetComponentLocation() + FVector(0.0, 0.0, OverHead) : GetActorLocation();
}

void AVillage::StopTalk(int32 InVillager)
{
	if (!States.IsValidIndex(InVillager)) return;
	Talks.RemoveAll([InVillager](const FVillageTalk& InTalk) { return InTalk.Has(InVillager); });
	States[InVillager].QuietUntil = GetWorld()->GetTimeSeconds() + VillagePrivate::FarmerRestSeconds;
	// They have met today.
	States[InVillager].CalledDay = LastDay;
}

void AVillage::AdvanceTalks(float InSeconds)
{
	const auto Now = GetWorld()->GetTimeSeconds();
	for (int32 Index = Talks.Num() - 1; Index >= 0; --Index)
	{
		auto& Talk = Talks[Index];
		Talk.Speeches[0].SecondsLeft -= InSeconds;
		if (Talk.Speeches[0].SecondsLeft <= 0.f) Talk.Speeches.RemoveAt(0);

		// Who went indoors is not heard any more.
		const auto bGone = !States[Talk.First].bShown || (!Talk.IsCall() && !States[Talk.Second].bShown);
		if (!Talk.Speeches.IsEmpty() && !bGone) continue;

		for (const int32 Villager : { Talk.First, Talk.Second }) if (Villager != INDEX_NONE) States[Villager].QuietUntil = Now + VillagePrivate::RestSeconds;
		if (!Talk.IsCall()) NextChat.Add(VillagePrivate::MakePair(Talk.First, Talk.Second), Now + VillagePrivate::PairRestSeconds);
		Talks.RemoveAt(Index);
	}
}

bool AVillage::CanChat(int32 InVillager) const
{
	const auto& State = States[InVillager];
	if (!State.bShown || State.bDirected || (Stage && Stage->Has(InVillager)) || State.Walk.IsMeeting() || GetWorld()->GetTimeSeconds() < State.QuietUntil || FindTalk(InVillager)) return false;

	// Not half inside a wall.
	const auto& Layout = GetWorld()->GetSubsystem<UTileWorldSubsystem>()->GetGrid().GetLayout();
	return !VillagePrivate::FindBuildingAt(Plan, Layout.WorldToTile(FVector(State.Walk.GetLocation(), 0.0)));
}

bool AVillage::CanMeet(int32 InVillager, int32 InOther) const
{
	const auto& One = States[InVillager].Walk;
	const auto& Other = States[InOther].Walk;
	if (FVector2D::Distance(One.GetLocation(), Other.GetLocation()) > VillagePrivate::ChatDistance) return false;

	// Two on the same way would stop again and again, and customers wait for whoever is on the way to work.
	const auto IsLate = [this](int32 InWho)
	{
		return States[InWho].Walk.IsWalking() && VillageSchedule::GetPlace(InWho, LastDay, LastHour + VillageWalk::MaxLeadHours, false,
			VillageSchedule::GetShopHours()) == VillageSchedule::EVillagerLocation::Work;
	};
	if (IsLate(InVillager) || IsLate(InOther)) return false;
	constexpr double SameWay = 0.3;
	return !One.IsWalking() || !Other.IsWalking() || FVector2D::DotProduct(One.GetHeading(), Other.GetHeading()) < SameWay;
}

void AVillage::StartTalks(const FVector2D& InFarmer)
{
	const auto Now = GetWorld()->GetTimeSeconds();
	const auto GetFarmerDistance = [this, &InFarmer](int32 InVillager) { return FVector2D::Distance(InFarmer, States[InVillager].Walk.GetLocation()); };

	if (bHome && Now >= NextCall)
	{
		const auto* Life = GetWorld()->GetSubsystem<UVillageLifeSubsystem>();
		for (int32 Villager = 0; Villager < States.Num(); ++Villager)
		{
			if (States[Villager].CalledDay == LastDay || GetFarmerDistance(Villager) > VillagePrivate::CallDistance || !CanChat(Villager)) continue;
			if (Life && Life->GetLife().HasTalked(Villager, LastDay)) continue;
			StartCall(Villager);
			break;
		}
	}

	const auto IsBesideTalk = [this](int32 InVillager)
	{
		const auto Location = States[InVillager].Walk.GetLocation();
		return Talks.ContainsByPredicate([this, &Location](const FVillageTalk& InTalk)
		{
			return FVector2D::Distance(States[InTalk.First].Walk.GetLocation(), Location) < VillagePrivate::TalkGap;
		});
	};

	// Not always the same ones first.
	const int32 Count = States.Num();
	const int32 MaxTalks = Plan.IsTown() ? VillagePrivate::MaxTownTalks : VillagePrivate::MaxTalks;
	for (int32 Step = 0; Step < Count; ++Step)
	{
		const int32 Villager = (Step + ChatCount) % Count;
		if (GetFarmerDistance(Villager) > VillagePrivate::HearDistance || !CanChat(Villager) || IsBesideTalk(Villager)) continue;
		for (int32 OtherStep = 1; OtherStep < Count; ++OtherStep)
		{
			if (Talks.Num() >= MaxTalks) return;
			const int32 Other = (Villager + OtherStep) % Count;
			const auto* Next = NextChat.Find(VillagePrivate::MakePair(Villager, Other));
			if ((Next && Now < *Next) || !CanChat(Other) || !CanMeet(Villager, Other)) continue;
			StartChat(Villager, Other);
			break;
		}
	}
}

FVillagerMoment AVillage::MakeMoment(int32 InVillager) const
{
	const auto* World = GetWorld();
	if (const auto* Person = GetPerson(InVillager))
	{
		const auto* Controller = World->GetFirstPlayerController();
		const auto Context = Person->MakeContext(Controller ? Controller->FindComponentByClass<UFarmerComponent>() : nullptr);
		if (Context.Village) return VillageStation::GetMoment(Context);
	}

	// Strangers know nothing of the farmer.
	FVillagerMoment Moment;
	Moment.Villager = InVillager;
	Moment.Day = LastDay;
	Moment.Season = FarmCalendar::GetSeason(LastDay);
	return Moment;
}

const FVillageChatLine* AVillage::PickLine(const FVillagerMoment& InMoment, int32 InOther)
{
	const auto Seed = HashCombine(HashCombine(GetTypeHash(PlanSeed.Get(0)), GetTypeHash(LastDay)), GetTypeHash(ChatCount * 64 + RecentLines.Num() + CallCount));
	const auto* Line = VillageChat::Pick(VillageChat::GetLines(), Folk, InMoment, InOther, RecentLines, static_cast<int32>(Seed));
	if (!Line) return nullptr;

	RecentLines.Remove(FName(Line->Id));
	RecentLines.Add(FName(Line->Id));
	if (RecentLines.Num() > VillagePrivate::MaxRecentLines) RecentLines.RemoveAt(0);
	return Line;
}

void AVillage::StartChat(int32 InVillager, int32 InOther)
{
	FVillageTalk Talk;
	Talk.First = InVillager;
	Talk.Second = InOther;
	// They take turns to begin.
	int32 Begins = InVillager;
	int32 Replies = InOther;
	for (int32 Exchange = 0; Exchange < VillageChat::GetExchanges(Folk.GetTie(InVillager, InOther)); ++Exchange)
	{
		const auto Moment = MakeMoment(Begins);
		const auto* Line = PickLine(Moment, Replies);
		if (!Line) break;

		const auto Text = VillageChat::Format(Line->Text, *Line, Folk, Moment, Replies);
		const auto Reply = VillageChat::Format(Line->Reply, *Line, Folk, Moment, Replies);
		Talk.Speeches.Add({ Begins, Text, VillageChat::GetSeconds(Text) });
		Talk.Speeches.Add({ Replies, Reply, VillageChat::GetSeconds(Reply) });
		UE_LOG(LogCFGVillage, Verbose, TEXT("Chat %d, hour %.2f, %d and %d (%s): %s / %s"), ChatCount, LastHour, Begins, Replies, Line->Id, *Text.ToString(), *Reply.ToString());
		Swap(Begins, Replies);
	}
	if (Talk.Speeches.IsEmpty()) return;

	Talks.Add(MoveTemp(Talk));
	++ChatCount;
}

void AVillage::StartCall(int32 InVillager)
{
	States[InVillager].CalledDay = LastDay;
	NextCall = GetWorld()->GetTimeSeconds() + VillagePrivate::CallRestSeconds;
	const auto Moment = MakeMoment(InVillager);
	const auto* Line = PickLine(Moment, INDEX_NONE);
	if (!Line) return;

	const auto Text = VillageChat::Format(Line->Text, *Line, Folk, Moment, INDEX_NONE);
	auto& Talk = Talks.AddDefaulted_GetRef();
	Talk.First = InVillager;
	Talk.Speeches.Add({ InVillager, Text, VillageChat::GetSeconds(Text) });
	UE_LOG(LogCFGVillage, Verbose, TEXT("Call, hour %.2f, %d (%s): %s"), LastHour, InVillager, Line->Id, *Text.ToString());
	++CallCount;
}
