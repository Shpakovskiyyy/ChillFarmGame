#include "PathWearVisuals.h"

#include "PathWearSubsystem.h"
#include "PlaceableShapes.h"
#include "TileWorldSubsystem.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"


namespace PathWearVisualsPrivate
{
	const FVector PatchScale(0.98, 0.98, 0.01);
	constexpr double PatchHeight = 1.0;
	const FLinearColor PatchColor(0.3f, 0.2f, 0.11f);
}


APathWearVisuals::APathWearVisuals()
{
	PrimaryActorTick.bCanEverTick = false;
	Patches = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Patches"));
	Patches->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Patches->SetCanEverAffectNavigation(false);
	Patches->SetCastShadow(false);
	RootComponent = Patches;
}

void APathWearVisuals::Bind(UPathWearSubsystem& InPathWear)
{
	PathWear = &InPathWear;
	Patches->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	if (auto* Base = LoadObject<UMaterialInterface>(nullptr, PlaceableShapes::MaterialPath))
	{
		auto* Material = UMaterialInstanceDynamic::Create(Base, this);
		Material->SetVectorParameterValue(TEXT("Color"), PathWearVisualsPrivate::PatchColor);
		Patches->SetMaterial(0, Material);
	}
	InPathWear.OnPathsChanged.AddUObject(this, &APathWearVisuals::Redraw);
	Redraw();
}

void APathWearVisuals::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (auto* Subsystem = PathWear.Get()) Subsystem->OnPathsChanged.RemoveAll(this);
	Super::EndPlay(EndPlayReason);
}

void APathWearVisuals::Redraw()
{
	using namespace PathWearVisualsPrivate;

	const auto* Subsystem = PathWear.Get();
	const auto* Tiles = Subsystem ? Subsystem->GetTileWorld() : nullptr;
	TArray<FTransform> Transforms;
	if (Tiles)
	{
		for (const auto& Pair : Subsystem->GetWear().GetAll())
		{
			const auto* Tile = Tiles->GetGrid().FindTile(Pair.Key);
			// A flat patch would float over a slope.
			if (!Tile || Tile->IsSlope() || !Subsystem->GetWear().IsTrodden(Pair.Key)) continue;
			const auto Centre = Tiles->GetLayout().TileCenter(Pair.Key, TileData::GetTopLevel(*Tile));
			Transforms.Emplace(FRotator::ZeroRotator, Centre + FVector(0.0, 0.0, PatchHeight), PatchScale);
		}
	}
	Patches->ClearInstances();
	if (!Transforms.IsEmpty()) Patches->AddInstances(Transforms, false, true);
}
