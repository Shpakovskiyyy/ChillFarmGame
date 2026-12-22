#include "Village.h"

#include "DayCycleSubsystem.h"
#include "FarmCalendar.h"
#include "FarmStation.h"
#include "TerrainSettings.h"
#include "TileTerrain.h"
#include "TileWorldSubsystem.h"
#include "VillageBoxes.h"
#include "VillageSchedule.h"
#include "WeatherSubsystem.h"

#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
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
}


AVillage::AVillage()
{
	// The posts change on the hour or with the rain, so a look now and then is enough.
	constexpr float VillagerUpdateSeconds = 0.5f;
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = VillagerUpdateSeconds;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	static ConstructorHelpers::FObjectFinder<USkeletalMesh> Manny(TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple"));
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> Quinn(TEXT("/Game/Characters/Mannequins/Meshes/SKM_Quinn_Simple"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> MannyIdle(TEXT("/Game/Characters/Mannequins/Animations/Manny/MM_Idle"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> QuinnIdle(TEXT("/Game/Characters/Mannequins/Animations/Quinn/MF_Idle"));
	for (int32 Villager = 0; Villager < VillagePosts::VillagerCount; ++Villager)
	{
		// The seed seller is told from the other two by the figure.
		const auto bQuinn = Villager == 1;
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
	}
}

void AVillage::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateVillagers();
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
	UpdateVillagers();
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
	}
}

void AVillage::UpdateVillagers()
{
	const auto* World = GetWorld();
	const auto* TileWorld = World ? World->GetSubsystem<UTileWorldSubsystem>() : nullptr;
	const auto* DayCycle = World ? World->GetSubsystem<UDayCycleSubsystem>() : nullptr;
	if (!TileWorld || !TileWorld->HasTiles() || !DayCycle || Plan.Buildings.IsEmpty()) return;

	const auto* Weather = World->GetSubsystem<UWeatherSubsystem>();
	const auto bRaining = Weather && Weather->HasSeed() && Weather->GetNow().bRaining;
	const auto Hour = FarmCalendar::ToClockHour(DayCycle->GetTimeOfDay01());
	const auto NewPosts = VillagePosts::GetPosts(Plan, TileWorld->GetGrid(), DayCycle->GetDay(), Hour, bRaining, VillageSchedule::GetShopHours());
	for (int32 Villager = 0; Villager < NewPosts.Num(); ++Villager)
	{
		if (!Posts.IsValidIndex(Villager) || !(Posts[Villager] == NewPosts[Villager])) MoveVillager(Villager, NewPosts[Villager]);
	}
	Posts = NewPosts;
}

void AVillage::MoveVillager(int32 InVillager, const FVillagerPost& InPost)
{
	auto* Mesh = Villagers[InVillager].Get();
	Mesh->SetVisibility(!InPost.bIndoors);
	// Nobody to click on indoors.
	auto* Person = GetPerson(InVillager);
	if (Person) Person->SetActorEnableCollision(!InPost.bIndoors);
	if (InPost.bIndoors) return;

	const auto& Grid = GetWorld()->GetSubsystem<UTileWorldSubsystem>()->GetGrid();
	auto Location = Grid.GetLayout().TileCenter(InPost.Tile, Grid.GetTile(InPost.Tile).Height);
	if (UTerrainSettings::UseSmoothTerrain())
	{
		Location.Z = TileTerrain::GetSurfaceZ(Grid, GetDefault<UTerrainSettings>()->Shape, FVector2D(Location));
	}

	// The mannequin's own front is +Y.
	constexpr double MeshYawOffset = -90.0;
	const auto Look = VillagePrivate::GetLookOffset(Plan, InPost.Tile);
	const auto Yaw = FVector(Look.X, Look.Y, 0.0).Rotation().Yaw + MeshYawOffset;
	Mesh->SetWorldLocationAndRotation(Location, FRotator(0.0, Yaw, 0.0));
	if (Person) Person->SetActorLocation(Location);
}
