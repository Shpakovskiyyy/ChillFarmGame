#include "MineRoom.h"

#include "CFGCollision.h"
#include "FarmStation.h"
#include "MineSubsystem.h"

#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"


AMineRoom::AMineRoom()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AMineRoom::AddSlab(const FVector& InCentre, const FVector& InSize, const FLinearColor& InColor)
{
	constexpr double CubeSize = 100.0;
	auto* Slab = NewObject<UStaticMeshComponent>(this);
	Slab->SetupAttachment(RootComponent);
	Slab->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Slab->SetRelativeLocation(InCentre);
	Slab->SetRelativeScale3D(InSize / CubeSize);
	// Ground to walk on and to point at, like the terrain.
	Slab->SetCollisionProfileName(TEXT("BlockAll"));
	Slab->SetCollisionResponseToChannel(CFGCollision::Ground, ECR_Block);
	Slab->SetCanEverAffectNavigation(false);
	if (auto* Parent = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
	{
		auto* Material = UMaterialInstanceDynamic::Create(Parent, this);
		Material->SetVectorParameterValue(TEXT("Color"), InColor);
		Slab->SetMaterial(0, Material);
	}
	Slab->RegisterComponent();
}

void AMineRoom::AddBlocker(const FVector& InCentre, const FVector& InSize)
{
	auto* Blocker = NewObject<UBoxComponent>(this);
	Blocker->SetupAttachment(RootComponent);
	Blocker->SetRelativeLocation(InCentre);
	Blocker->SetBoxExtent(InSize * 0.5);
	Blocker->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Blocker->SetCollisionResponseToAllChannels(ECR_Ignore);
	Blocker->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	Blocker->SetCanEverAffectNavigation(false);
	Blocker->RegisterComponent();
}

void AMineRoom::AddLamp(const FVector& InLocation)
{
	constexpr float Brightness = 6000.f;
	constexpr float Reach = 1200.f;
	auto* Lamp = NewObject<UPointLightComponent>(this);
	Lamp->SetupAttachment(RootComponent);
	Lamp->SetRelativeLocation(InLocation);
	Lamp->SetIntensity(Brightness);
	Lamp->SetAttenuationRadius(Reach);
	Lamp->SetLightColor(FLinearColor(1.f, 0.75f, 0.45f));
	Lamp->SetCastShadows(false);
	Lamp->RegisterComponent();
}

void AMineRoom::Build(double InTileSize)
{
	constexpr double FloorThickness = 50.0;
	// Low, so the near walls do not hide the rocks behind them. What stops the farmer is higher than a jump.
	constexpr double WallHeight = 90.0;
	constexpr double BlockHeight = 400.0;
	constexpr double LampHeight = 250.0;
	// Dark rock all around, instead of the sky. It lies below the floor.
	constexpr double AroundSize = 16000.0;
	const FLinearColor AroundColor(0.012f, 0.011f, 0.012f);
	const FLinearColor FloorColor(0.16f, 0.13f, 0.11f);
	const FLinearColor WallColor(0.09f, 0.08f, 0.08f);

	const FVector2D Inner((2 * MineFloor::HalfWidth + 1) * InTileSize, (2 * MineFloor::HalfDepth + 1) * InTileSize);
	AddSlab(FVector(0.0, 0.0, -0.5 * FloorThickness), FVector(Inner.X + 2.0 * InTileSize, Inner.Y + 2.0 * InTileSize, FloorThickness), FloorColor);
	AddSlab(FVector(0.0, 0.0, -1.5 * FloorThickness), FVector(AroundSize, AroundSize, FloorThickness), AroundColor);
	for (const double Side : { -1.0, 1.0 })
	{
		AddBlocker(FVector(Side * 0.5 * (Inner.X + InTileSize), 0.0, 0.5 * BlockHeight), FVector(InTileSize, Inner.Y + 2.0 * InTileSize, BlockHeight));
		AddBlocker(FVector(0.0, Side * 0.5 * (Inner.Y + InTileSize), 0.5 * BlockHeight), FVector(Inner.X, InTileSize, BlockHeight));
		AddSlab(FVector(Side * 0.5 * (Inner.X + InTileSize), 0.0, 0.5 * WallHeight), FVector(InTileSize, Inner.Y + 2.0 * InTileSize, WallHeight), WallColor);
		AddSlab(FVector(0.0, Side * 0.5 * (Inner.Y + InTileSize), 0.5 * WallHeight), FVector(Inner.X, InTileSize, WallHeight), WallColor);
		AddLamp(FVector(Side * 0.25 * Inner.X, 0.0, LampHeight));
	}

	auto Spawn = [this, InTileSize](const FIntPoint& InTile, TFunctionRef<void(AFarmStation&)> InSetUp) -> AFarmStation*
	{
		const FTransform Transform(GetActorLocation() + FVector(InTile.X * InTileSize, InTile.Y * InTileSize, 0.0));
		auto* Station = GetWorld()->SpawnActorDeferred<AFarmStation>(AFarmStation::StaticClass(), Transform, this);
		if (!Station) return nullptr;
		InSetUp(*Station);
		Station->FinishSpawning(Transform);
		return Station;
	};
	Others.Add(Spawn(FIntPoint::ZeroValue, [](AFarmStation& InStation) { InStation.SetKind(EFarmStationKind::MineLadder); }));
	Others.Add(Spawn(MineFloor::ClayTile, [](AFarmStation& InStation) { InStation.SetKind(EFarmStationKind::MineClay); }));

	auto* Mine = GetWorld()->GetSubsystem<UMineSubsystem>();
	if (!Mine) return;
	const auto Tiles = Mine->GetRockTiles();
	for (int32 Rock = 0; Rock < Tiles.Num(); ++Rock)
	{
		Rocks.Add(Spawn(Tiles[Rock], [Rock](AFarmStation& InStation) { InStation.SetMineRock(Rock); }));
	}
	Mine->OnChanged.AddUObject(this, &AMineRoom::Update);
	Update();
}

void AMineRoom::Update()
{
	auto* Mine = GetWorld() ? GetWorld()->GetSubsystem<UMineSubsystem>() : nullptr;
	if (!Mine) return;
	const auto& Saved = Mine->GetRocks();
	for (int32 Rock = 0; Rock < Rocks.Num(); ++Rock)
	{
		if (!Rocks[Rock] || !Saved.IsValidIndex(Rock)) continue;
		Rocks[Rock]->SetActorHiddenInGame(Saved[Rock].bBroken);
		Rocks[Rock]->SetActorEnableCollision(!Saved[Rock].bBroken);
	}
}

void AMineRoom::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (auto* Mine = GetWorld() ? GetWorld()->GetSubsystem<UMineSubsystem>() : nullptr) Mine->OnChanged.RemoveAll(this);
	for (auto& Rock : Rocks) if (Rock) Rock->Destroy();
	for (auto& Other : Others) if (Other) Other->Destroy();
	Super::EndPlay(EndPlayReason);
}
