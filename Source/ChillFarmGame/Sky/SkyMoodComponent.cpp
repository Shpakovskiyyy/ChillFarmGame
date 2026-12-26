#include "SkyMoodComponent.h"

#include "ChimneySmoke.h"
#include "PlaceableShapes.h"
#include "SkyController.h"
#include "TileWorldSubsystem.h"
#include "Village.h"
#include "VillageModels.h"
#include "VillagePlan.h"
#include "VillagerPosts.h"
#include "WeatherSubsystem.h"
#include "WindSubsystem.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"


DEFINE_LOG_CATEGORY_STATIC(LogCFGMood, Log, All);

namespace SkyMoodComponentPrivate
{
	const TCHAR* const Sphere = TEXT("/Engine/BasicShapes/Sphere.Sphere");
	const TCHAR* const Cube = TEXT("/Engine/BasicShapes/Cube.Cube");

	// Motes appear this near the farmer and are dropped a little further out, in cm.
	constexpr double SpawnRadius = 1300.0;
	constexpr double DropRadius = 2200.0;

	// At most this many new ones of a kind in one frame, so they do not pop up all at once.
	constexpr int32 SpawnsPerFrame = 1;

	// Larger than life: the farming camera is 2,000 cm away, where a real firefly is less than a pixel.
	constexpr double FireflySize = 0.24;
	const FVector LeafSize(0.32, 0.2, 0.02);
	const FVector WingSize(0.26, 0.24, 0.02);

	constexpr double LeafStartHeight = 420.0;
	constexpr double LeafFallSpeed = 65.0;
	constexpr double LeafDriftPerWind = 80.0;

	// How far one flies from its place.
	constexpr double FireflyWander = 90.0;
	constexpr double ButterflyWander = 150.0;

	// Seconds a mote takes to grow and to shrink away.
	constexpr float FadeSeconds = 0.8f;

	constexpr double SmokeRadius = 6000.0;
	constexpr float ChimneyCheckSeconds = 1.f;

	// The haze at full fog. The farming camera is 2,000 cm away, so it has to start before that.
	constexpr float FogHazeStart = 600.f;
	constexpr float FogHazeEnd = 4500.f;
	constexpr float FogHazeMax = 0.85f;

	const FName HazeStartName(TEXT("HazeStart"));
	const FName HazeEndName(TEXT("HazeEnd"));
	const FName HazeMaxName(TEXT("HazeMax"));

	void Fill(UInstancedStaticMeshComponent* InPart, const TArray<FTransform>& InPlaces)
	{
		if (!InPart) return;
		if (InPart->GetInstanceCount() == InPlaces.Num())
		{
			if (!InPlaces.IsEmpty()) InPart->BatchUpdateInstancesTransforms(0, InPlaces, true, true, true);
			return;
		}
		InPart->ClearInstances();
		if (!InPlaces.IsEmpty()) InPart->AddInstances(InPlaces, false, true);
	}

	FAutoConsoleCommandWithWorld MoodReportCommand(
		TEXT("CFG.Mood.Report"),
		TEXT("Logs the fog, dew, fireflies, leaves, butterflies and chimney smoke shown now."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* InWorld)
		{
			for (TActorIterator<ASkyController> It(InWorld); It; ++It)
			{
				if (It->Mood) It->Mood->Report();
			}
		}));
}


void USkyMoodComponent::BeginPlay()
{
	using namespace SkyMoodComponentPrivate;

	Super::BeginPlay();

	auto* Glow = GlowMaterial.LoadSynchronous();
	if (!Glow) UE_LOG(LogCFGMood, Warning, TEXT("No glow material (run -run=MoodSetup): no fireflies."));
	Parts.Add(Glow ? MakePart(Sphere, Glow) : nullptr);
	Parts.Add(MakePart(Cube, MakeColor(FLinearColor(0.7f, 0.24f, 0.04f))));
	Parts.Add(MakePart(Cube, MakeColor(FLinearColor(1.f, 0.85f, 0.6f))));
	Smoke = MakePart(Sphere, MakeColor(FLinearColor(0.62f, 0.62f, 0.66f)));
	FindHaze();
}

UInstancedStaticMeshComponent* USkyMoodComponent::MakePart(const TCHAR* InMesh, UMaterialInterface* InMaterial)
{
	// Not attached: the instances are placed in the world.
	auto* Part = NewObject<UInstancedStaticMeshComponent>(GetOwner());
	Part->SetMobility(EComponentMobility::Movable);
	Part->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, InMesh));
	Part->SetMaterial(0, InMaterial);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetCanEverAffectNavigation(false);
	Part->SetCastShadow(false);
	Part->RegisterComponent();
	return Part;
}

UMaterialInterface* USkyMoodComponent::MakeColor(const FLinearColor& InColor)
{
	auto* Base = LoadObject<UMaterialInterface>(nullptr, PlaceableShapes::MaterialPath);
	auto* Material = Base ? UMaterialInstanceDynamic::Create(Base, this) : nullptr;
	if (Material) Material->SetVectorParameterValue(TEXT("Color"), InColor);
	return Material;
}

void USkyMoodComponent::FindHaze()
{
	using namespace SkyMoodComponentPrivate;

	for (TActorIterator<APostProcessVolume> It(GetWorld()); It; ++It)
	{
		for (auto& Blendable : It->Settings.WeightedBlendables.Array)
		{
			auto* Material = Cast<UMaterialInterface>(Blendable.Object);
			if (!Material || !Material->GetScalarParameterValue(HazeStartName, HazeStart) || !Material->GetScalarParameterValue(HazeEndName, HazeEnd)
				|| !Material->GetScalarParameterValue(HazeMaxName, HazeMax)) continue;
			auto* Copy = UMaterialInstanceDynamic::Create(Material, this);
			Blendable.Object = Copy;
			Hazes.Add(Copy);
		}
	}
	if (Hazes.IsEmpty()) UE_LOG(LogCFGMood, Log, TEXT("No toon haze in this level: no morning fog on the ground."));
}

void USkyMoodComponent::Show(const FSkyMood& InMood, float InDeltaSeconds)
{
	const auto* Player = GetWorld()->GetFirstPlayerController();
	const APawn* Pawn = Player ? Player->GetPawn() : nullptr;
	Seconds += InDeltaSeconds;

	ShowFog(InMood.Fog);
	if (!Pawn || Parts.Num() != static_cast<int32>(EMote::Count)) return;
	ShowMotes(EMote::Firefly, InMood.Fireflies, Pawn->GetActorLocation(), InDeltaSeconds);
	ShowMotes(EMote::Leaf, InMood.Leaves, Pawn->GetActorLocation(), InDeltaSeconds);
	ShowMotes(EMote::Butterfly, InMood.Butterflies, Pawn->GetActorLocation(), InDeltaSeconds);

	ChimneySeconds -= InDeltaSeconds;
	if (ChimneySeconds <= 0.f)
	{
		ChimneySeconds = SkyMoodComponentPrivate::ChimneyCheckSeconds;
		FindChimneys(Pawn->GetActorLocation());
	}
	ShowSmoke();
}

void USkyMoodComponent::ShowFog(float InFog)
{
	using namespace SkyMoodComponentPrivate;

	if (FMath::IsNearlyEqual(InFog, ShownFog, 0.001f)) return;
	ShownFog = InFog;
	for (const auto& Haze : Hazes)
	{
		Haze->SetScalarParameterValue(HazeStartName, FMath::Lerp(HazeStart, FMath::Min(HazeStart, FogHazeStart), InFog));
		Haze->SetScalarParameterValue(HazeEndName, FMath::Lerp(HazeEnd, FMath::Min(HazeEnd, FogHazeEnd), InFog));
		Haze->SetScalarParameterValue(HazeMaxName, FMath::Lerp(HazeMax, FMath::Max(HazeMax, FogHazeMax), InFog));
	}
}

FVector2D USkyMoodComponent::GetWind() const
{
	const auto* Wind = GetWorld()->GetSubsystem<UWindSubsystem>();
	return Wind ? Wind->GetState().GetDirection() * Wind->GetState().Speed : FVector2D::ZeroVector;
}

// Buildings, trees and rocks fill their tiles, and motes fly through walls.
bool USkyMoodComponent::IsFreeAround(const FVector& InPlace, double InWander) const
{
	const auto* Tiles = GetWorld()->GetSubsystem<UTileWorldSubsystem>();
	for (const auto X : { -1.0, 0.0, 1.0 })
	{
		for (const auto Y : { -1.0, 0.0, 1.0 })
		{
			const auto* Tile = Tiles->FindTileAt(InPlace + FVector(X, Y, 0.0) * InWander);
			if (Tile && Tile->HasFlag(ETileFlags::Occupied)) return false;
		}
	}
	return true;
}

void USkyMoodComponent::ShowMotes(EMote InKind, int32 InWanted, const FVector& InFarmer, float InDeltaSeconds)
{
	using namespace SkyMoodComponentPrivate;

	auto* Part = Parts[static_cast<int32>(InKind)].Get();
	auto& Live = Motes[static_cast<int32>(InKind)];
	const auto* Tiles = GetWorld()->GetSubsystem<UTileWorldSubsystem>();
	if (!Part || !Tiles || !Tiles->HasTiles()) return;

	const auto Wind = GetWind();
	for (int32 Index = Live.Num() - 1; Index >= 0; --Index)
	{
		auto& Mote = Live[Index];
		Mote.Age += InDeltaSeconds;
		if (InKind == EMote::Leaf) Mote.Place += FVector(Wind * LeafDriftPerWind, -LeafFallSpeed) * InDeltaSeconds;
		if (Mote.Age >= Mote.Life || FVector::DistSquared2D(Mote.Place, InFarmer) > FMath::Square(DropRadius)) Live.RemoveAtSwap(Index);
	}

	// When fewer are wanted, the ones in the air live out their time.
	for (int32 Spawn = 0; Spawn < SpawnsPerFrame && Live.Num() < InWanted && InDeltaSeconds > 0.f; ++Spawn)
	{
		const auto Around = FMath::RandPointInCircle(static_cast<float>(SpawnRadius));
		FIntPoint Tile;
		const auto* Data = Tiles->FindTileAt(InFarmer + FVector(Around, 0.0), &Tile);
		if (!Data || (Data->IsWater() && InKind == EMote::Butterfly)) continue;
		if (InKind != EMote::Leaf && !IsFreeAround(InFarmer + FVector(Around, 0.0), InKind == EMote::Butterfly ? ButterflyWander : FireflyWander)) continue;

		FMote Mote;
		Mote.Place = FVector(FVector2D(InFarmer) + Around, Tiles->GetLayout().LevelToZ(TileData::GetTopLevel(*Data)));
		Mote.Phase = FMath::FRandRange(0.f, UE_TWO_PI);
		if (InKind == EMote::Leaf)
		{
			const auto Height = LeafStartHeight * FMath::FRandRange(0.6, 1.0);
			Mote.Place.Z += Height;
			Mote.Life = static_cast<float>(Height / LeafFallSpeed);
		}
		else
		{
			Mote.Place.Z += FMath::FRandRange(50.0, 170.0);
			Mote.Life = FMath::FRandRange(8.f, 16.f);
		}
		Live.Add(Mote);
	}

	TArray<FTransform> Places;
	Places.Reserve(Live.Num() * 2);
	for (const auto& Mote : Live)
	{
		const double Fade = FMath::Clamp(FMath::Min(Mote.Age, Mote.Life - Mote.Age) / FadeSeconds, 0.f, 1.f);
		const auto Turn = Mote.Age + Mote.Phase;
		switch (InKind)
		{
			case EMote::Firefly:
			{
				const FVector Wander(FireflyWander * FMath::Sin(Turn * 0.5), FireflyWander * FMath::Cos(Turn * 0.37), 25.0 * FMath::Sin(Turn * 0.9));
				// A dark one keeps its instance, too small to be seen.
				const auto Size = 0.001 + FireflySize * Fade * SkyMood::GetFireflyGlow(Mote.Age, Mote.Phase);
				Places.Emplace(FQuat::Identity, Mote.Place + Wander, FVector(Size));
				break;
			}
			case EMote::Leaf:
			{
				const FRotator Tumble(FMath::RadiansToDegrees(Turn * 1.3), FMath::RadiansToDegrees(Turn * 0.7), 40.0 * FMath::Sin(Turn * 2.0));
				const FVector Sway(35.0 * FMath::Sin(Turn * 1.8), 35.0 * FMath::Cos(Turn * 1.4), 0.0);
				Places.Emplace(Tumble, Mote.Place + Sway, LeafSize * FMath::Max(Fade, 0.01));
				break;
			}
			default:
			{
				const FVector Wander(ButterflyWander * FMath::Sin(Turn * 0.7), ButterflyWander * FMath::Sin(Turn * 0.45), 30.0 * FMath::Sin(Turn * 2.3));
				const FRotator Heading(0.0, FMath::RadiansToDegrees(FMath::Atan2(0.45 * FMath::Cos(Turn * 0.45), 0.7 * FMath::Cos(Turn * 0.7))), 0.0);
				const auto Flap = 60.0 * FMath::Sin(Turn * 14.0);
				for (const auto Side : { -1.0, 1.0 })
				{
					const auto Wing = Heading.Quaternion() * FRotator(0.0, 0.0, Side * Flap).Quaternion();
					const auto Scale = WingSize * FMath::Max(Fade, 0.01);
					Places.Emplace(Wing, Mote.Place + Wander + Wing.RotateVector(FVector(0.0, Side * 50.0 * WingSize.Y, 0.0)), Scale);
				}
				break;
			}
		}
	}
	Fill(Part, Places);
}

void USkyMoodComponent::FindChimneys(const FVector& InFarmer)
{
	using namespace SkyMoodComponentPrivate;

	Chimneys.Reset();
	const auto* World = GetWorld();
	const auto* Tiles = World->GetSubsystem<UTileWorldSubsystem>();
	const auto* Weather = World->GetSubsystem<UWeatherSubsystem>();
	if (!Tiles || !Tiles->HasTiles() || !Weather || !Weather->HasSeed()) return;

	for (TActorIterator<AVillage> Village(World); Village; ++Village)
	{
		const auto& Plan = Village->GetPlan();
		if (FVector::DistSquared2D(Tiles->GetLayout().TileCenter(Plan.Centre), InFarmer) > FMath::Square(SmokeRadius)) continue;

		const auto Homes = VillagePosts::GetHousesInUse(Plan, Village->GetPosts());
		for (const auto& Building : Plan.Buildings)
		{
			const auto* Ground = Tiles->GetGrid().FindTile(Building.NW);
			const auto ChimneyTop = Ground ? VillageModels::FindSmoke(Building, Tiles->GetLayout(), Ground->Height) : TOptional<FVector>();
			if (!ChimneyTop) continue;
			const auto Amount = ChimneySmoke::Amount(static_cast<float>(Weather->GetTemperature()), Homes.Contains(Building.NW));
			if (Amount <= 0.f) continue;
			Chimneys.Add({ *ChimneyTop, Amount });
		}
	}
}

void USkyMoodComponent::ShowSmoke()
{
	const auto Wind = GetWind();
	TArray<FTransform> Places;
	for (const auto& Chimney : Chimneys)
	{
		for (int32 Index = 0; Index < SkyMood::PuffsPerChimney; ++Index)
		{
			const auto Puff = SkyMood::GetPuff(Index, Seconds, Chimney.Amount, Wind);
			Places.Emplace(FQuat::Identity, Chimney.Top + Puff.Offset, FVector(FMath::Max(Puff.Scale, 0.001f)));
		}
	}
	SkyMoodComponentPrivate::Fill(Smoke, Places);
}

void USkyMoodComponent::Report() const
{
	const auto Count = [this](EMote InKind) { return Motes[static_cast<int32>(InKind)].Num(); };
	UE_LOG(LogCFGMood, Log, TEXT("Fog %.2f on %d toon materials (haze %.0f to %.0f, at most %.2f, without fog), %d fireflies%s, %d leaves, %d butterflies, %d smoking chimneys"),
		ShownFog, Hazes.Num(), HazeStart, HazeEnd, HazeMax, Count(EMote::Firefly), !Parts.IsEmpty() && Parts[0] ? TEXT("") : TEXT(" (no material)"),
		Count(EMote::Leaf), Count(EMote::Butterfly), Chimneys.Num());
	if (const auto* Sky = Cast<ASkyController>(GetOwner())) UE_LOG(LogCFGMood, Log, TEXT("Sky lights: %s"), *Sky->DescribeLights());
	for (const auto& Chimney : Chimneys) UE_LOG(LogCFGMood, Log, TEXT("  Smoke %.2f at %s"), Chimney.Amount, *Chimney.Top.ToCompactString());
}
