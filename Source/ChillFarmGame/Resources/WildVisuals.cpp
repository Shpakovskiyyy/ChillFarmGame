#include "WildVisuals.h"

#include "GemRocks.h"
#include "GemValue.h"
#include "PlaceableShapes.h"
#include "ResourceSubsystem.h"
#include "TileWorldSubsystem.h"
#include "WildSubsystem.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"


namespace WildVisualsPrivate
{
	const TCHAR* const Sphere = TEXT("/Engine/BasicShapes/Sphere.Sphere");
	const TCHAR* const Cylinder = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
	const TCHAR* const Cone = TEXT("/Engine/BasicShapes/Cone.Cone");

	// Around a bush, about where its leaves end.
	const FVector BerrySpots[] = { { 34.0, 6.0, 42.0 }, { -20.0, 28.0, 50.0 }, { -14.0, -30.0, 36.0 } };
	// Crystals stand around the rock, so its own mesh hides none of them from every side.
	const FVector GemSpots[] = { { 40.0, 30.0, 0.32 }, { -40.0, 24.0, 0.26 }, { -14.0, -44.0, 0.36 } };
	const FVector HerbSpots[] = { { 0.0, 0.0, 12.0 }, { 14.0, 8.0, 9.0 }, { -10.0, 12.0, 9.0 } };

	// Berries are too small to see from further away.
	constexpr int32 BerryDrawDistance = 6000;
}


AWildVisuals::AWildVisuals()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Berries = MakePart(TEXT("Berries"));
	Stems = MakePart(TEXT("Stems"));
	Caps = MakePart(TEXT("Caps"));
	Herbs = MakePart(TEXT("Herbs"));
	Clay = MakePart(TEXT("Clay"));
	for (int32 Clarity = 0; Clarity <= GemValue::MaxClarity; ++Clarity) Gems.Add(MakePart(*FString::Printf(TEXT("Gems%d"), Clarity)));
	Berries->SetCullDistances(0, WildVisualsPrivate::BerryDrawDistance);
}

UInstancedStaticMeshComponent* AWildVisuals::MakePart(const TCHAR* InName)
{
	auto* Part = CreateDefaultSubobject<UInstancedStaticMeshComponent>(InName);
	Part->SetupAttachment(RootComponent);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetCanEverAffectNavigation(false);
	Part->SetCastShadow(false);
	return Part;
}

void AWildVisuals::SetLook(UInstancedStaticMeshComponent& InPart, const TCHAR* InMesh, const FLinearColor& InColor)
{
	InPart.SetStaticMesh(LoadObject<UStaticMesh>(nullptr, InMesh));
	auto* Base = LoadObject<UMaterialInterface>(nullptr, PlaceableShapes::MaterialPath);
	if (!Base) return;
	auto* Material = UMaterialInstanceDynamic::Create(Base, this);
	Material->SetVectorParameterValue(TEXT("Color"), InColor);
	InPart.SetMaterial(0, Material);
}

void AWildVisuals::Bind(UWildSubsystem& InWild)
{
	using namespace WildVisualsPrivate;
	Wild = &InWild;
	SetLook(*Berries, Sphere, FLinearColor(0.6f, 0.02f, 0.05f));
	SetLook(*Stems, Cylinder, FLinearColor(0.85f, 0.78f, 0.62f));
	SetLook(*Caps, Sphere, FLinearColor(0.55f, 0.2f, 0.08f));
	SetLook(*Herbs, Cone, FLinearColor(0.35f, 0.6f, 0.1f));
	SetLook(*Clay, Sphere, FLinearColor(0.42f, 0.2f, 0.12f));
	for (int32 Clarity = 0; Clarity < Gems.Num(); ++Clarity) SetLook(*Gems[Clarity], Cone, GemRocks::GetColor(Clarity));
	InWild.OnWildChanged.AddUObject(this, &AWildVisuals::HandleChanged);
	HandleChanged({});
}

void AWildVisuals::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (auto* Subsystem = Wild.Get()) Subsystem->OnWildChanged.RemoveAll(this);
	Super::EndPlay(EndPlayReason);
}

void AWildVisuals::HandleChanged(TConstArrayView<FIntPoint> InTiles)
{
	const auto* Subsystem = Wild.Get();
	if (!Subsystem) return;

	bForageDirty = true;
	if (InTiles.IsEmpty())
	{
		bBerriesDirty = true;
		bGemsDirty = true;
	}
	// A felled tree changes no berries, and there are thousands of them to draw.
	const auto* Resources = Subsystem->GetResources();
	for (const auto& Tile : InTiles)
	{
		if (DrawnBushes.Contains(Tile) != (Subsystem->GetBerries(Tile) > 0)) bBerriesDirty = true;
		if (DrawnGems.Contains(Tile) != (Resources && GemRocks::Find(Resources->FindResource(Tile)).IsSet())) bGemsDirty = true;
	}
}

void AWildVisuals::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bBerriesDirty) RedrawBerries();
	if (bForageDirty) RedrawForage();
	if (bGemsDirty) RedrawGems();
	bBerriesDirty = false;
	bForageDirty = false;
	bGemsDirty = false;
}

void AWildVisuals::RedrawBerries()
{
	const auto* Subsystem = Wild.Get();
	const auto* Tiles = Subsystem ? Subsystem->GetTileWorld() : nullptr;
	const auto* Resources = Subsystem ? Subsystem->GetResources() : nullptr;

	DrawnBushes.Reset();
	TArray<FTransform> Transforms;
	if (Tiles && Resources)
	{
		for (const auto& Pair : Resources->GetResources())
		{
			const auto* Tile = Subsystem->GetBerries(Pair.Key) > 0 ? Tiles->GetGrid().FindTile(Pair.Key) : nullptr;
			if (!Tile) continue;
			DrawnBushes.Add(Pair.Key);
			const auto Centre = Tiles->GetLayout().TileCenter(Pair.Key, TileData::GetTopLevel(*Tile));
			for (const auto& Spot : WildVisualsPrivate::BerrySpots) Transforms.Emplace(FQuat::Identity, Centre + Spot, FVector(0.14));
		}
	}
	Berries->ClearInstances();
	if (!Transforms.IsEmpty()) Berries->AddInstances(Transforms, false, true);
}

void AWildVisuals::RedrawForage()
{
	const auto* Subsystem = Wild.Get();
	const auto* Tiles = Subsystem ? Subsystem->GetTileWorld() : nullptr;

	TArray<FTransform> StemPlaces, CapPlaces, HerbPlaces, ClayPlaces;
	if (Tiles)
	{
		for (const auto& Pair : Subsystem->GetForage())
		{
			const auto* Tile = Tiles->GetGrid().FindTile(Pair.Key);
			if (!Tile) continue;
			const auto Centre = Tiles->GetLayout().TileCenter(Pair.Key, TileData::GetTopLevel(*Tile));
			if (Pair.Value == EForageKind::Mushroom)
			{
				StemPlaces.Emplace(FQuat::Identity, Centre + FVector(0.0, 0.0, 10.0), FVector(0.09, 0.09, 0.2));
				CapPlaces.Emplace(FQuat::Identity, Centre + FVector(0.0, 0.0, 22.0), FVector(0.3, 0.3, 0.16));
			}
			else if (Pair.Value == EForageKind::Clay) ClayPlaces.Emplace(FQuat::Identity, Centre + FVector(0.0, 0.0, 4.0), FVector(0.55, 0.45, 0.2));
			else
			{
				for (const auto& Spot : WildVisualsPrivate::HerbSpots) HerbPlaces.Emplace(FQuat::Identity, Centre + Spot, FVector(0.12, 0.12, Spot.Z / 50.0));
			}
		}
	}
	const auto Fill = [](UInstancedStaticMeshComponent& InPart, const TArray<FTransform>& InPlaces)
	{
		InPart.ClearInstances();
		if (!InPlaces.IsEmpty()) InPart.AddInstances(InPlaces, false, true);
	};
	Fill(*Stems, StemPlaces);
	Fill(*Caps, CapPlaces);
	Fill(*Herbs, HerbPlaces);
	Fill(*Clay, ClayPlaces);
}

void AWildVisuals::RedrawGems()
{
	const auto* Subsystem = Wild.Get();
	const auto* Tiles = Subsystem ? Subsystem->GetTileWorld() : nullptr;
	const auto* Resources = Subsystem ? Subsystem->GetResources() : nullptr;
	DrawnGems.Reset();
	TArray<TArray<FTransform>> Places;
	Places.SetNum(Gems.Num());
	if (Tiles && Resources)
	{
		for (const auto& Pair : Resources->GetResources())
		{
			const auto Gem = GemRocks::Find(&Pair.Value);
			const auto* Tile = Gem.IsSet() ? Tiles->GetGrid().FindTile(Pair.Key) : nullptr;
			if (!Tile || !Places.IsValidIndex(Gem->Clarity)) continue;

			DrawnGems.Add(Pair.Key);
			const auto Centre = Tiles->GetLayout().TileCenter(Pair.Key, TileData::GetTopLevel(*Tile));
			// One crystal for each carat. The cone's middle is its origin, and it is 100 high.
			for (int32 Carat = 0; Carat < FMath::Min<int32>(Gem->Carats, UE_ARRAY_COUNT(WildVisualsPrivate::GemSpots)); ++Carat)
			{
				const auto& Spot = WildVisualsPrivate::GemSpots[Carat];
				Places[Gem->Clarity].Emplace(FQuat::Identity, Centre + FVector(Spot.X, Spot.Y, Spot.Z * 50.0), FVector(0.14, 0.14, Spot.Z));
			}
		}
	}
	for (int32 Clarity = 0; Clarity < Gems.Num(); ++Clarity)
	{
		Gems[Clarity]->ClearInstances();
		if (!Places[Clarity].IsEmpty()) Gems[Clarity]->AddInstances(Places[Clarity], false, true);
	}
}
