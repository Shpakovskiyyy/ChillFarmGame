#include "FarmAnimal.h"

#include "AnimalSubsystem.h"
#include "AnimalWalk.h"
#include "FarmStation.h"
#include "StationLot.h"
#include "CropSubsystem.h"
#include "DayCycleSubsystem.h"
#include "FarmCalendar.h"
#include "ResourceSubsystem.h"
#include "TerrainSettings.h"
#include "TileTerrain.h"
#include "TileWorldSubsystem.h"
#include "WeatherSubsystem.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"

#define LOCTEXT_NAMESPACE "FarmAnimal"


namespace FarmAnimalPrivate
{
	constexpr float HenSpeed = 70.f;
	constexpr float HerdSpeed = 50.f;
	constexpr float RestMinSeconds = 1.5f;
	constexpr float RestMaxSeconds = 6.f;
	// Cows and sheep stand and graze longer.
	constexpr float HerdRestFactor = 2.f;

	constexpr float DogSpeed = 420.f;
	// It starts to follow at the first distance and stops at the second, so it never crowds the farmer.
	constexpr float DogFollowDistance = 350.f;
	constexpr float DogStopDistance = 180.f;
	// Left further behind than this it catches up out of sight.
	constexpr float DogLostDistance = 2500.f;
	// How far from the henhouse a dog that is not yet fond of the farmer goes along, in tiles.
	constexpr int32 DogFarmRadiusTiles = 20;
	// The affection from which it follows everywhere.
	constexpr int32 DogDevotion = 80;

	constexpr float DrawDistance = 8000.f;
	constexpr double ArrivedDistance = 2.0;
	constexpr double ChickScale = 0.55;
}


AFarmAnimal::AFarmAnimal()
{
	PrimaryActorTick.bCanEverTick = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	Head = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Head"));
	for (UStaticMeshComponent* Mesh : { Body.Get(), Head.Get() })
	{
		Mesh->SetupAttachment(Root);
		Mesh->SetCanEverAffectNavigation(false);
		// Only the cursor finds it.
		Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Mesh->SetCollisionResponseToAllChannels(ECR_Ignore);
		Mesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	}
}

void AFarmAnimal::BeginPlay()
{
	Super::BeginPlay();
	BuildLook();
	SetShown(false);
}

void AFarmAnimal::BuildLook()
{
	auto* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	auto* ShapeMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	auto Shape = [this, Sphere, ShapeMaterial](UStaticMeshComponent* InMesh, const FVector& InLocation, const FVector& InScale, const FLinearColor& InColor)
	{
		InMesh->SetStaticMesh(Sphere);
		InMesh->SetCullDistance(FarmAnimalPrivate::DrawDistance);
		InMesh->SetRelativeLocation(InLocation);
		InMesh->SetRelativeScale3D(InScale);
		if (!ShapeMaterial) return;
		auto* Material = UMaterialInstanceDynamic::Create(ShapeMaterial, this);
		Material->SetVectorParameterValue(TEXT("Color"), InColor);
		InMesh->SetMaterial(0, Material);
	};

	// Placeholders, looking along X. The engine sphere is 100 units with its pivot in the middle.
	if (IsDog())
	{
		Shape(Body, FVector(0.0, 0.0, 30.0), FVector(0.7, 0.3, 0.35), FLinearColor(0.42f, 0.25f, 0.12f));
		Shape(Head, FVector(38.0, 0.0, 50.0), FVector(0.3, 0.25, 0.25), FLinearColor(0.5f, 0.32f, 0.17f));
		return;
	}

	const auto* Animals = GetWorld()->GetSubsystem<UAnimalSubsystem>();
	const auto* InHerd = Animals ? Animals->GetYard().FindInHerd(Id) : nullptr;
	if (InHerd && InHerd->Kind == EHerdKind::Cow)
	{
		Shape(Body, FVector(0.0, 0.0, 65.0), FVector(1.3, 0.65, 0.75), FLinearColor(0.55f, 0.33f, 0.2f));
		Shape(Head, FVector(72.0, 0.0, 95.0), FVector(0.45, 0.35, 0.38), FLinearColor(0.88f, 0.84f, 0.76f));
	}
	else if (InHerd)
	{
		Shape(Body, FVector(0.0, 0.0, 45.0), FVector(0.85, 0.6, 0.6), FLinearColor(0.93f, 0.91f, 0.85f));
		Shape(Head, FVector(45.0, 0.0, 62.0), FVector(0.28, 0.22, 0.26), FLinearColor(0.12f, 0.1f, 0.1f));
	}
	else
	{
		Shape(Body, FVector(0.0, 0.0, 16.0), FVector(0.34, 0.24, 0.26), FLinearColor(0.9f, 0.86f, 0.76f));
		Shape(Head, FVector(15.0, 0.0, 33.0), FVector(0.13, 0.12, 0.14), FLinearColor(0.75f, 0.2f, 0.12f));
	}
}

FText AFarmAnimal::Pet()
{
	auto* Animals = GetWorld()->GetSubsystem<UAnimalSubsystem>();
	if (!Animals) return FText::GetEmpty();

	const int32 Day = Animals->GetDay();
	if (IsDog())
	{
		return Animals->Change([Day](FAnimalYard& InOutYard) { return InOutYard.PetDog(Day); })
			? FText::Format(LOCTEXT("DogPetted", "The dog wags its tail. Affection {0}"), FText::AsNumber(Animals->GetYard().GetDogAffection(Day)))
			: LOCTEXT("DogPettedAlready", "The dog has been petted today");
	}

	const auto bPetted = Animals->Change([this, Day](FAnimalYard& InOutYard) { return InOutYard.Pet(Id, Day); });
	const auto* Animal = Animals->GetYard().FindAnimal(Id);
	if (!Animal) return FText::GetEmpty();
	return FText::Format(bPetted ? LOCTEXT("AnimalPetted", "{0} likes that") : LOCTEXT("AnimalPettedAlready", "{0} has been petted today. Happiness {1}"),
		FText::FromString(Animal->Name), FText::AsNumber(Animal->Happiness));
}

void AFarmAnimal::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const auto* TileWorld = GetWorld()->GetSubsystem<UTileWorldSubsystem>();
	if (!TileWorld || !TileWorld->HasTiles() || !GetWorld()->GetSubsystem<UAnimalSubsystem>()) return;

	if (IsDog())
	{
		TickDog(DeltaSeconds);
	}
	else
	{
		TickGrazer(DeltaSeconds);
	}
}

bool AFarmAnimal::IsIndoors() const
{
	if (const auto* DayCycle = GetWorld()->GetSubsystem<UDayCycleSubsystem>())
	{
		if (FarmCalendar::ToClockHour(DayCycle->GetTimeOfDay01()) >= AnimalWalk::GoInHour) return true;
		if (FarmCalendar::GetSeason(DayCycle->GetDay()) == EFarmSeason::Winter) return true;
	}
	const auto* Weather = GetWorld()->GetSubsystem<UWeatherSubsystem>();
	return Weather && Weather->HasSeed() && Weather->GetNow().bRaining;
}

bool AFarmAnimal::IsFreeTile(const FIntPoint& InTile) const
{
	const auto* World = GetWorld();
	const auto* Data = World->GetSubsystem<UTileWorldSubsystem>()->GetGrid().FindTile(InTile);
	const auto* Resources = World->GetSubsystem<UResourceSubsystem>();
	const auto* Crops = World->GetSubsystem<UCropSubsystem>();
	return Data && AnimalWalk::IsFree(*Data) && !(Resources && Resources->HasResource(InTile)) && !(Crops && Crops->HasCrop(InTile));
}

void AFarmAnimal::TickGrazer(float InDeltaSeconds)
{
	using namespace FarmAnimalPrivate;

	const auto* TileWorld = GetWorld()->GetSubsystem<UTileWorldSubsystem>();
	const auto* Animals = GetWorld()->GetSubsystem<UAnimalSubsystem>();
	const auto& Yard = Animals->GetYard();
	const auto* Hen = Yard.FindHen(Id);
	const auto HomeTile = Hen ? Yard.HouseTile : Yard.FindInHerd(Id) ? Yard.BarnTile : FIntPoint::NoneValue;
	if (HomeTile == FIntPoint::NoneValue || IsIndoors())
	{
		Tile = FIntPoint::NoneValue;
		SetShown(false);
		return;
	}

	RestSeconds -= InDeltaSeconds;
	auto RollRest = [Hen]() { return FMath::FRandRange(RestMinSeconds, RestMaxSeconds) * (Hen ? 1.f : HerdRestFactor); };
	auto IsFree = [this](const FIntPoint& InTile) { return IsFreeTile(InTile); };
	const auto& Layout = TileWorld->GetLayout();
	const auto Front = HomeTile + StationLot::GetFrontOffset(FarmStations::GetLotSize(Hen ? EFarmStationKind::Henhouse : EFarmStationKind::Barn));
	if (Tile == FIntPoint::NoneValue)
	{
		// They come out one after the other, each when its own rest is over.
		if (RestSeconds > 0.f) return;
		RestSeconds = RollRest();
		const auto Door = AnimalWalk::FindDoor(TileWorld->GetGrid(), Front, IsFree);
		if (Door == FIntPoint::NoneValue) return;

		Tile = Door;
		SetActorScale3D(FVector(!Hen || FAnimalYard::IsGrown(*Hen, Animals->GetDay()) ? 1.0 : ChickScale));
		PlaceAt(FVector2D(Layout.TileCenter(Tile)));
		SetShown(true);
		return;
	}

	if (!WalkTo(FVector2D(Layout.TileCenter(Tile)), Hen ? HenSpeed : HerdSpeed, InDeltaSeconds) || RestSeconds > 0.f) return;
	RestSeconds = RollRest();
	Tile = AnimalWalk::Wander(TileWorld->GetGrid(), Tile, Front, FMath::FRand(), IsFree);
}

void AFarmAnimal::TickDog(float InDeltaSeconds)
{
	using namespace FarmAnimalPrivate;

	const auto* TileWorld = GetWorld()->GetSubsystem<UTileWorldSubsystem>();
	const auto* Animals = GetWorld()->GetSubsystem<UAnimalSubsystem>();
	const auto* Controller = GetWorld()->GetFirstPlayerController();
	const APawn* Farmer = Controller ? Controller->GetPawn() : nullptr;
	FIntPoint FarmerTile;
	if (!Farmer || !TileWorld->FindTileAt(Farmer->GetActorLocation(), &FarmerTile)) return;

	const auto& Yard = Animals->GetYard();
	const auto Away = FarmerTile - Yard.HouseTile;
	const auto bNearFarm = Yard.HouseTile == FIntPoint::NoneValue || FMath::Max(FMath::Abs(Away.X), FMath::Abs(Away.Y)) <= DogFarmRadiusTiles;
	const auto bComesAlong = bNearFarm || Yard.GetDogAffection(Animals->GetDay()) >= DogDevotion;
	const FVector2D FarmerAt(Farmer->GetActorLocation());
	const auto Distance = FVector2D::Distance(FVector2D(GetActorLocation()), FarmerAt);

	if (bComesAlong && (!bShown || Distance > DogLostDistance))
	{
		PlaceAt(FarmerAt - FVector2D(Farmer->GetActorForwardVector()) * DogFollowDistance);
		SetShown(true);
		return;
	}

	if (Distance > DogFollowDistance) bFollowing = true;
	if (!bComesAlong || Distance < DogStopDistance) bFollowing = false;
	if (bFollowing) WalkTo(FarmerAt, DogSpeed, InDeltaSeconds);
}

bool AFarmAnimal::WalkTo(const FVector2D& InTarget, float InSpeed, float InDeltaSeconds)
{
	const FVector2D Here(GetActorLocation());
	const auto Way = InTarget - Here;
	const auto Distance = Way.Size();
	if (Distance <= FarmAnimalPrivate::ArrivedDistance) return true;

	const double Step = InSpeed * InDeltaSeconds;
	PlaceAt(Here + Way / Distance * FMath::Min(Distance, Step));
	SetActorRotation(FRotator(0.0, FMath::RadiansToDegrees(FMath::Atan2(Way.Y, Way.X)), 0.0));
	return false;
}

void AFarmAnimal::PlaceAt(const FVector2D& InLocation)
{
	const auto* TileWorld = GetWorld()->GetSubsystem<UTileWorldSubsystem>();
	FVector Location(InLocation, GetActorLocation().Z);
	if (const auto* Data = TileWorld->FindTileAt(Location))
	{
		// On water the dog swims at the surface instead of walking on the bed.
		const auto bOnTileLevel = Data->IsWater() || !UTerrainSettings::UseSmoothTerrain();
		Location.Z = bOnTileLevel
			? TileWorld->GetLayout().LevelToZ(Data->Height)
			: TileTerrain::GetSurfaceZ(TileWorld->GetGrid(), GetDefault<UTerrainSettings>()->Shape, InLocation);
	}
	SetActorLocation(Location);
}

void AFarmAnimal::SetShown(bool bInShown)
{
	if (bShown == bInShown) return;
	bShown = bInShown;
	SetActorHiddenInGame(!bInShown);
	SetActorEnableCollision(bInShown);
}

#undef LOCTEXT_NAMESPACE
