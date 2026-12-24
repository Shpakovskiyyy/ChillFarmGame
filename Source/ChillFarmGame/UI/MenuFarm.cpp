#include "MenuFarm.h"

#include "AnimalSubsystem.h"
#include "Bridge.h"
#include "BridgeSubsystem.h"
#include "CropGrowth.h"
#include "CropSubsystem.h"
#include "DayCycleSubsystem.h"
#include "FarmSaveGame.h"
#include "FarmSaveSubsystem.h"
#include "FarmlandRevert.h"
#include "FarmStation.h"
#include "FishingFloat.h"
#include "MenuHorizon.h"
#include "MenuScene.h"
#include "PlaceableSubsystem.h"
#include "SavedLand.h"
#include "SkyLookData.h"
#include "SkyMath.h"
#include "TerrainSettings.h"
#include "TileTerrain.h"
#include "TileVisualGrid.h"
#include "TileWorldSubsystem.h"
#include "Village.h"
#include "WeatherSubsystem.h"
#include "WorldFillSubsystem.h"

#include "Animation/AnimationAsset.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/LevelStreamingDynamic.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "ProceduralMeshComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogMenuFarm, Log, All);


namespace MenuFarmPrivate
{
	// The menu is black meanwhile, so most of a frame can go into the ground.
	constexpr double DrawMsPerFrame = 25.0;

	// The trees and the grass follow the ground a little later.
	constexpr double MinSettleSeconds = 1.5;

	// Better a picture with a hole than a black menu.
	constexpr double MaxStepSeconds = 15.0;

	// The mannequin front of the farmer's mesh is +Y.
	constexpr double MeshYawOffset = -90.0;

	// How far the farmer turns from the bank to the float, in degrees.
	constexpr double MaxCastTurn = 20.0;

	// Kept free of plants to each side of the line of sight to the float: a tuft is about this wide.
	constexpr double FloatSightHalfWidth = 70.0;

	// At rest: half turned to the camera, as in the placed scenes.
	constexpr double RestYaw = 150.0;

	// The rod in the right hand. The bone's fingers point along -Y and its thumb along -Z, where the rod leaves the
	// fist (ue_create_farmer_fish_clip.py).
	const FName RodBone(TEXT("hand_r"));
	const FTransform RodHold(FRotator(0.0, 0.0, 180.0), FVector(3.0, -7.0, 0.0));
	const FVector RodTip(0.0, 0.0, 128.0);

	// Nobody stands closer to the farmer than this.
	constexpr double Elbowroom = 250.0;
}


AMenuFarm::AMenuFarm()
	: FarmerMesh(FSoftObjectPath(TEXT("/Game/ChillFarmGame/Characters/Farmer/SK_Farmer.SK_Farmer")))
	, HarvestAnimation(FSoftObjectPath(TEXT("/Game/ChillFarmGame/Characters/Farmer/Animations/Stylized/A_Farmer_Harvest.A_Farmer_Harvest")))
	, WaterAnimation(FSoftObjectPath(TEXT("/Game/ChillFarmGame/Characters/Farmer/Animations/Stylized/A_Farmer_Water.A_Farmer_Water")))
	, FishAnimation(FSoftObjectPath(TEXT("/Game/ChillFarmGame/Characters/Farmer/Animations/Stylized/A_Farmer_Fish.A_Farmer_Fish")))
	, IdleAnimation(FSoftObjectPath(TEXT("/Game/ChillFarmGame/Characters/Farmer/Animations/Stylized/A_Farmer_Idle.A_Farmer_Idle")))
	, RodMesh(FSoftObjectPath(TEXT("/Game/ChillFarmGame/Tools/SM_FishingRod.SM_FishingRod")))
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

AMenuFarm* AMenuFarm::Start(UWorld& InWorld, const TSoftObjectPtr<UWorld>& InGameMap)
{
	auto* SaveWorld = InWorld.GetSubsystem<UFarmSaveSubsystem>();
	if (!SaveWorld || !UGameplayStatics::DoesSaveGameExist(UFarmSaveSubsystem::DefaultSlot, 0)) return nullptr;

	const auto StartTime = FPlatformTime::Seconds();
	const auto* Save = SaveWorld->ReadSlot(UFarmSaveSubsystem::DefaultSlot);
	if (!Save || !Save->bHasPlayer || !SaveWorld->ShowLand(*Save))
	{
		UE_LOG(LogMenuFarm, Log, TEXT("The save has no land to show behind the menu"));
		return nullptr;
	}

	auto* Farm = InWorld.SpawnActor<AMenuFarm>();
	if (!Farm) return nullptr;
	Farm->StartTime = StartTime;
	Farm->Save = Save;
	Farm->WaitForSunrise();
	if (!Farm->FindView() || !Farm->SpawnScene())
	{
		UE_LOG(LogMenuFarm, Log, TEXT("No clear view of the farm from where it was saved"));
		Farm->Remove();
		Farm->Destroy();
		return nullptr;
	}
	Farm->KeepViewFree();

	// Loaded first and shown once the menu's own sky is gone, so its sky controller finds only its own lights.
	ULevelStreamingDynamic::FLoadLevelInstanceParams Params(&InWorld, InGameMap.GetLongPackageName(), FTransform::Identity);
	Params.bInitiallyVisible = false;
	auto bLoading = false;
	Farm->GameLevel = ULevelStreamingDynamic::LoadLevelInstance(Params, bLoading);
	if (!bLoading || !Farm->GameLevel)
	{
		UE_LOG(LogMenuFarm, Warning, TEXT("Cannot load '%s' behind the menu"), *InGameMap.ToString());
		Farm->Remove();
		Farm->Destroy();
		return nullptr;
	}
	Farm->StepStart = FPlatformTime::Seconds();
	return Farm;
}

void AMenuFarm::WaitForSunrise() const
{
	auto* Days = GetWorld()->GetSubsystem<UDayCycleSubsystem>();
	if (!Days) return;

	const auto Saved = Days->GetTimeOfDay01();
	const auto Sky = SkyMath::Evaluate(GetDefault<USkyLookData>()->SunPath, Days->GetDay(), Saved);
	const auto Shown = MenuFarmRules::GetShownTimeOfDay01(Saved, Sky.SunriseHour);
	if (Shown > Saved) Days->RestoreTime(Days->GetDay(), Shown * UDayCycleSubsystem::GetDayLengthSeconds());
}

bool AMenuFarm::FindView()
{
	const auto& Grid = GetWorld()->GetSubsystem<UTileWorldSubsystem>()->GetGrid();
	const auto& Layout = Grid.GetLayout();
	Focus = Save->PlayerTransform.GetLocation();

	auto Ground = FMenuFarmGround{ Grid };
	const auto* Crops = GetWorld()->GetSubsystem<UCropSubsystem>();
	for (const auto& [Tile, Crop] : Crops->GetCrops())
	{
		if (!Crop.Type) continue;
		if (Crops->FindGiant(Tile)) Ground.Giants.Add(Tile);
		Ground.Crops.Add(Tile, CropGrowth::IsRipe(Crop.State, *Crop.Type));
		Ground.Sights.Add(Tile);
	}
	for (const auto& Pair : GetWorld()->GetSubsystem<UPlaceableSubsystem>()->GetThings()) Ground.Sights.Add(Pair.Key);
	for (const auto& Station : Save->Land.Stations) Ground.Sights.Add(Layout.WorldToTile(Station.Transform.GetLocation()));
	for (const auto& Village : Save->Land.Villages)
	{
		for (const auto& Building : Village.Buildings) Ground.Sights.Add(Building.NW + Building.Size / 2);
	}
	for (const auto& Saved : Save->Land.Bridges)
	{
		const FBridgeSite Site{ Saved.First, Saved.Along, Saved.Length };
		Ground.Bridges.Append(Site.GetBankTiles());
		Ground.Bridges.Append(Site.GetWaterTiles());
		Ground.Sights.Add(Saved.First);
		Ground.Sights.Add(Site.GetFarBank());
	}
	if (const auto* Revert = GetWorld()->GetSubsystem<UFarmlandRevertSubsystem>()) Ground.Weeds.Append(Revert->GetWeedyTiles());
	// Its rails hide the farmer's legs like weeds do.
	Ground.Weeds.Append(Ground.Bridges);
	const auto* Weather = GetWorld()->GetSubsystem<UWeatherSubsystem>();
	Ground.bRaining = Weather && Weather->HasSeed() && Weather->GetNow().bRaining;

	const auto Found = MenuFarmRules::FindView(Ground, Layout.WorldToTile(Focus));
	if (Found) View = *Found;
	if (Found && !Ground.Giants.IsEmpty())
	{
		UE_LOG(LogMenuFarm, Log, TEXT("Giant crops cover %d tiles, %s"), Ground.Giants.Num(),
			MenuFarmRules::IsClear(Ground, View.Tile, View.Yaw) ? TEXT("none before the farmer") : TEXT("some before the farmer"));
	}
	return Found.IsSet();
}

bool AMenuFarm::SpawnScene()
{
	const auto* Animation = &IdleAnimation;
	if (View.Activity == EMenuActivity::Harvest) Animation = &HarvestAnimation;
	if (View.Activity == EMenuActivity::Water) Animation = &WaterAnimation;
	if (View.Activity == EMenuActivity::Shore) Animation = &FishAnimation;

	const auto& Grid = GetWorld()->GetSubsystem<UTileWorldSubsystem>()->GetGrid();
	auto Location = Grid.GetLayout().TileCenter(View.Tile, Grid.GetTile(View.Tile).Height);
	if (UTerrainSettings::UseSmoothTerrain())
	{
		Location.Z = TileTerrain::GetSurfaceZ(Grid, GetDefault<UTerrainSettings>()->Shape, FVector2D(Location));
	}

	Scene = GetWorld()->SpawnActor<AMenuScene>(AMenuScene::StaticClass(), FTransform(FRotator(0.0, View.Yaw, 0.0), Location));
	if (!Scene) return false;

	const auto bLooks = View.Look != FIntPoint::ZeroValue;
	auto LookYaw = FVector(View.Look.X, View.Look.Y, 0.0).Rotation().Yaw;
	if (View.Activity == EMenuActivity::Shore)
	{
		// A little towards the float, which is seldom straight ahead. All the way would hide the rod behind them.
		const auto Way = MenuFarmRules::GetCastTile(Grid, View.Tile, View.Look, View.Yaw) - View.Tile;
		const auto Turn = FRotator::NormalizeAxis(FVector(Way.X, Way.Y, 0.0).Rotation().Yaw - LookYaw);
		LookYaw += FMath::Clamp(Turn, -MenuFarmPrivate::MaxCastTurn, MenuFarmPrivate::MaxCastTurn);
	}
	const auto FarmerYaw = bLooks
		? LookYaw + MenuFarmPrivate::MeshYawOffset - View.Yaw
		: MenuFarmPrivate::RestYaw;
	Scene->SetUp(FarmerMesh.LoadSynchronous(), Animation->LoadSynchronous(), FarmerYaw,
		FTransform(FRotator(MenuFarmRules::CameraPitch, MenuFarmRules::CameraYaw, 0.0), MenuFarmRules::CameraOffset));
	if (View.Activity == EMenuActivity::Shore) CastLine();
	UE_LOG(LogMenuFarm, Log, TEXT("The menu's farmer stands at (%d, %d), activity %d, seen along %.0f degrees"),
		View.Tile.X, View.Tile.Y, static_cast<int32>(View.Activity), View.Yaw);
	return true;
}

void AMenuFarm::CastLine()
{
	const auto* Rod = Scene->GiveTool(RodMesh.LoadSynchronous(), MenuFarmPrivate::RodBone, MenuFarmPrivate::RodHold);
	Float = Rod ? GetWorld()->SpawnActor<AFishingFloat>() : nullptr;
	if (!Float) return;

	const auto& Grid = GetWorld()->GetSubsystem<UTileWorldSubsystem>()->GetGrid();
	const auto Cast = MenuFarmRules::GetCastTile(Grid, View.Tile, View.Look, View.Yaw);
	const auto Tip = Rod->GetComponentTransform().TransformPosition(MenuFarmPrivate::RodTip);
	Float->Place(Tip, AFishingFloat::GetWaterPlace(Grid, Cast));
	Float->Follow(*Rod, MenuFarmPrivate::RodTip);
	UE_LOG(LogMenuFarm, Log, TEXT("The float lies at (%d, %d), %s"), Cast.X, Cast.Y,
		MenuFarmRules::IsFloatSeen(Grid, View.Tile, Cast, View.Yaw) ? TEXT("in sight") : TEXT("out of sight"));
}

void AMenuFarm::KeepViewFree() const
{
	auto* Fill = GetWorld()->GetSubsystem<UWorldFillSubsystem>();
	if (!Fill) return;

	const auto FloatPlace = Float ? TOptional<FVector>(Float->GetActorLocation()) : TOptional<FVector>();
	Fill->SetCoverCeiling([Farmer = Scene->GetActorLocation(), Yaw = View.Yaw, FloatPlace](const FVector2D& InPlace) -> TOptional<double>
	{
		const auto Limit = MenuFarmRules::GetCoverLimit(InPlace, FVector2D(Farmer), Yaw);
		auto Ceiling = Limit ? TOptional<double>(Farmer.Z + *Limit) : TOptional<double>();
		if (!FloatPlace) return Ceiling;

		// Nor may anything reach the line of sight to the float.
		const auto Camera = Farmer + MenuFarmRules::CameraOffset.RotateAngleAxis(Yaw, FVector::UpVector);
		const auto Way = *FloatPlace - Camera;
		const auto Distance = FVector2D(Way).Size();
		const auto Direction = FVector2D(Way) / Distance;
		const auto FromCamera = InPlace - FVector2D(Camera);
		const auto Along = FromCamera | Direction;
		if (Along <= 0.0 || Along >= Distance || FMath::Abs(FromCamera ^ Direction) > MenuFarmPrivate::FloatSightHalfWidth) return Ceiling;

		const auto Sight = Camera.Z + Way.Z * Along / Distance;
		return FMath::Min(Sight, Ceiling.Get(Sight));
	});
}

void AMenuFarm::DrawHorizon()
{
	const auto* Settings = GetDefault<UTerrainSettings>();
	FProcMeshSection Ground, Water;
	MenuHorizon::Build(GetWorld()->GetSubsystem<UTileWorldSubsystem>()->GetGrid(), Save->Land.First, Save->Land.End, Settings->Shape,
		Visuals->MakeTerrainPalette(), FVector2D(Focus), Visuals->StreamRadius, Ground, Water);

	Horizon = NewObject<UProceduralMeshComponent>(this);
	Horizon->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Horizon->SetCanEverAffectNavigation(false);
	Horizon->SetCastShadow(false);
	Horizon->SetAbsolute(true, true, true);
	Horizon->SetupAttachment(RootComponent);
	Horizon->SetProcMeshSection(0, Ground);
	Horizon->SetMaterial(0, Settings->TerrainMaterial.LoadSynchronous());
	if (!Water.ProcIndexBuffer.IsEmpty())
	{
		Horizon->SetProcMeshSection(1, Water);
		Horizon->SetMaterial(1, Settings->WaterMaterial.LoadSynchronous());
	}
	Horizon->RegisterComponent();
}

void AMenuFarm::SpawnBuildings() const
{
	auto* World = GetWorld();
	for (const auto& Saved : Save->Land.Stations)
	{
		auto* Station = World->SpawnActorDeferred<AFarmStation>(AFarmStation::StaticClass(), Saved.Transform);
		if (!Station) continue;
		Station->SetKind(Saved.Kind);
		Station->FinishSpawning(Saved.Transform);
	}

	const auto& Grid = World->GetSubsystem<UTileWorldSubsystem>()->GetGrid();
	for (const auto& Saved : Save->Land.Villages)
	{
		const auto* Centre = Grid.FindTile(Saved.Centre);
		if (!Centre) continue;

		FVillagePlan Plan;
		Plan.Centre = Saved.Centre;
		for (const auto& Building : Saved.Buildings) Plan.Buildings.Add({ Building.Kind, Building.NW, Building.Size, Building.Facing });
		auto* Village = World->SpawnActor<AVillage>(AVillage::StaticClass(), FTransform(Grid.GetLayout().TileCenter(Saved.Centre, Centre->Height)));
		if (!Village) continue;

		Village->SetKeptFree([Farmer = FVector2D(Scene->GetActorLocation()), Yaw = View.Yaw](const FVector2D& InPlace)
		{
			return FVector2D::Distance(InPlace, Farmer) < MenuFarmPrivate::Elbowroom || MenuFarmRules::GetCoverLimit(InPlace, Farmer, Yaw).IsSet();
		});
		Village->Build(Plan, Saved.bHome);
	}

	SpawnBridges();
	if (auto* Animals = World->GetSubsystem<UAnimalSubsystem>()) Animals->StartActors();
	UE_LOG(LogMenuFarm, Log, TEXT("On the land: %d crops, %d placed things, %d stations, %d villages, %d bridges"),
		World->GetSubsystem<UCropSubsystem>()->NumCrops(), World->GetSubsystem<UPlaceableSubsystem>()->GetThings().Num(),
		Save->Land.Stations.Num(), Save->Land.Villages.Num(), Save->Land.Bridges.Num());
}

void AMenuFarm::SpawnBridges() const
{
	auto* World = GetWorld();
	auto* BridgeWorld = World->GetSubsystem<UBridgeSubsystem>();
	if (!BridgeWorld) return;

	TArray<FBridgeSite> Sites;
	TArray<FIntPoint> Repaired;
	for (const auto& Saved : Save->Land.Bridges)
	{
		Sites.Add({ Saved.First, Saved.Along, Saved.Length });
		if (Saved.bRepaired) Repaired.Add(Saved.First);
	}
	BridgeWorld->Show(Sites, Repaired);

	const auto& Grid = World->GetSubsystem<UTileWorldSubsystem>()->GetGrid();
	for (int32 Index = 0; Index < Sites.Num(); ++Index)
	{
		if (auto* Bridge = World->SpawnActor<ABridge>()) Bridge->Build(Sites[Index], Index, Grid);
	}
}

void AMenuFarm::RemoveMenuSky() const
{
	TArray<AActor*> Old;
	for (AActor* Actor : GetWorld()->PersistentLevel->Actors)
	{
		if (Actor && (Actor->IsA<ADirectionalLight>() || Actor->IsA<ASkyLight>() || Actor->IsA<ASkyAtmosphere>())) Old.Add(Actor);
	}
	for (auto* Actor : Old) Actor->Destroy();
}

void AMenuFarm::Tick(float DeltaSeconds)
{
	using namespace MenuFarmPrivate;
	Super::Tick(DeltaSeconds);
	if (Step == EStep::Done) return;

	const auto Now = FPlatformTime::Seconds();
	const auto bLate = Now - StepStart > MaxStepSeconds;
	const auto Advance = [this, Now](EStep InStep)
	{
		Step = InStep;
		StepStart = Now;
	};

	switch (Step)
	{
		case EStep::Loading:
		{
			if (GameLevel->GetLevelStreamingState() == ELevelStreamingState::FailedToLoad || (bLate && !GameLevel->HasLoadedLevel()))
			{
				UE_LOG(LogMenuFarm, Warning, TEXT("The game's map did not load behind the menu"));
				Finish(false);
				return;
			}
			if (!GameLevel->HasLoadedLevel()) return;

			RemoveMenuSky();
			GameLevel->SetShouldBeVisible(true);
			SpawnBuildings();
			Advance(EStep::Appearing);
			return;
		}
		case EStep::Appearing:
		{
			if (!GameLevel->IsLevelVisible() && !bLate) return;

			TActorIterator<ATileVisualGrid> It(GetWorld());
			if (!It)
			{
				UE_LOG(LogMenuFarm, Warning, TEXT("The game's map has no tile grid to draw the farm with"));
				Finish(true);
				return;
			}
			Visuals = *It;
			// Without regions: their distant ground needs the whole map, and only this window of it is here.
			Visuals->BeginRebuild(*GetWorld()->GetSubsystem<UTileWorldSubsystem>(), SavedLand::ChunkTiles, false, Focus);
			if (UTerrainSettings::UseSmoothTerrain()) DrawHorizon();
			Advance(EStep::Drawing);
			return;
		}
		case EStep::Drawing:
		{
			float Fraction;
			if (Visuals.IsValid() && !Visuals->ContinueRebuild(DrawMsPerFrame, Fraction) && !bLate) return;
			Advance(EStep::Settling);
			return;
		}
		default:
		{
			const auto bSettled = Now - StepStart > MinSettleSeconds && (!Visuals.IsValid() || Visuals->IsSettled());
			if (bSettled || bLate) Finish(true);
			return;
		}
	}
}

void AMenuFarm::Finish(bool bInShown)
{
	Step = EStep::Done;
	SetActorTickEnabled(false);
	UE_LOG(LogMenuFarm, Log, TEXT("The farm behind the menu is %s after %.2f s"), bInShown ? TEXT("ready") : TEXT("not shown"),
		FPlatformTime::Seconds() - StartTime);
	if (!bInShown) Remove();
	OnFinished.ExecuteIfBound(bInShown);
}

void AMenuFarm::Remove()
{
	if (Scene) Scene->Destroy();
	Scene = nullptr;
	if (Float) Float->Destroy();
	Float = nullptr;
	if (Horizon) Horizon->DestroyComponent();
	Horizon = nullptr;
	// The trees, crops and everything else on the land go with it.
	GetWorld()->GetSubsystem<UTileWorldSubsystem>()->ClearWorld();
}
