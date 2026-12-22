#include "PlaceableVisuals.h"

#include "PlaceableShapes.h"
#include "PlaceableSubsystem.h"
#include "TileWorldSubsystem.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"


namespace PlaceableVisualsPrivate
{
	constexpr float FireLightIntensity = 3000.f;
	constexpr float FireLightRadius = 700.f;
	constexpr double FireLightHeight = 70.0;

	const FIntPoint Neighbours[] = { { 0, -1 }, { 1, 0 }, { 0, 1 }, { -1, 0 } };
}


APlaceableVisuals::APlaceableVisuals()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void APlaceableVisuals::Bind(UPlaceableSubsystem& InPlaceables)
{
	Placeables = &InPlaceables;
	InPlaceables.OnPlaceablesChanged.AddUObject(this, &APlaceableVisuals::HandleChanged);
	InPlaceables.OnPlaceablesReset.AddUObject(this, &APlaceableVisuals::RedrawAll);
	RedrawAll();
}

void APlaceableVisuals::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (auto* Subsystem = Placeables.Get())
	{
		Subsystem->OnPlaceablesChanged.RemoveAll(this);
		Subsystem->OnPlaceablesReset.RemoveAll(this);
	}
	Super::EndPlay(EndPlayReason);
}

bool APlaceableVisuals::FindTileOf(const UPrimitiveComponent* InComponent, FIntPoint& OutTile) const
{
	const auto* Tile = TileOfComponent.Find(InComponent);
	if (!Tile) return false;
	OutTile = *Tile;
	return true;
}

void APlaceableVisuals::HandleChanged(TConstArrayView<FIntPoint> InTiles)
{
	// A fence that came or went also turns the fences next to it.
	TSet<FIntPoint> Affected;
	for (const auto& Tile : InTiles)
	{
		Affected.Add(Tile);
		for (const auto& Offset : PlaceableVisualsPrivate::Neighbours) Affected.Add(Tile + Offset);
	}
	for (const auto& Tile : Affected) Redraw(Tile);
}

void APlaceableVisuals::RedrawAll()
{
	TArray<FIntPoint> Old;
	Drawn.GetKeys(Old);
	for (const auto& Tile : Old) Remove(Tile);

	const auto* Subsystem = Placeables.Get();
	if (!Subsystem) return;
	for (const auto& Pair : Subsystem->GetThings()) Redraw(Pair.Key);
}

void APlaceableVisuals::Redraw(const FIntPoint& InTile)
{
	using namespace PlaceableVisualsPrivate;

	const auto* Subsystem = Placeables.Get();
	const auto* Tiles = Subsystem ? Subsystem->GetTileWorld() : nullptr;
	const auto* Thing = Subsystem ? Subsystem->FindThing(InTile) : nullptr;
	const auto* Tile = Tiles ? Tiles->GetGrid().FindTile(InTile) : nullptr;
	if (!Thing || !Thing->Type || !Tile)
	{
		Remove(InTile);
		return;
	}

	const UPlaceableType& Type = *Thing->Type;
	const auto bFence = Type.Kind == EPlaceableKind::Fence || Type.Kind == EPlaceableKind::Gate;
	const uint8 Mask = bFence ? Subsystem->GetFenceMask(InTile) : 0;
	const auto bLit = PlaceableRules::IsFireLit(*Thing);
	const auto TreeStage = PlaceableRules::GetTreeStage(*Thing);
	if (const auto* Old = Drawn.Find(InTile); Old && Old->Type == &Type && Old->FenceMask == Mask && Old->bLit == bLit
		&& Old->TreeStage == TreeStage) return;

	Remove(InTile);
	FPlaceablePieces Pieces;
	Pieces.Type = &Type;
	Pieces.FenceMask = Mask;
	Pieces.bLit = bLit;
	Pieces.TreeStage = TreeStage;

	const auto Centre = Tiles->GetLayout().TileCenter(InTile, TileData::GetTopLevel(*Tile));
	const FRotator Turn(0.0, PlaceableShapes::GetYaw(Type, Mask), 0.0);
	auto AddMesh = [this, &Pieces, &Type, &InTile](UStaticMesh* InMesh, const FTransform& InTransform, UMaterialInterface* InMaterial)
	{
		auto* Component = NewObject<UStaticMeshComponent>(this);
		Component->SetStaticMesh(InMesh);
		if (InMaterial) Component->SetMaterial(0, InMaterial);
		Component->SetWorldTransform(InTransform);
		Component->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
		Component->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
		if (!Type.BlocksWalking()) Component->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		Component->SetCanEverAffectNavigation(Type.BlocksWalking());
		Component->SetupAttachment(RootComponent);
		Component->RegisterComponent();
		Pieces.Components.Add(Component);
		TileOfComponent.Add(Component, InTile);
	};

	if (auto* Mesh = bFence ? nullptr : Type.Mesh.LoadSynchronous())
	{
		AddMesh(Mesh, FTransform(Centre), nullptr);
	}
	else
	{
		for (const auto& Shape : PlaceableShapes::Get(Type, Mask, bLit, TreeStage))
		{
			const FTransform Transform(Turn, Centre + Turn.RotateVector(Shape.Location), Shape.Scale);
			AddMesh(LoadObject<UStaticMesh>(nullptr, Shape.Mesh), Transform, GetMaterial(Shape.Color));
		}
	}

	if (bLit)
	{
		auto* Light = NewObject<UPointLightComponent>(this);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetWorldLocation(Centre + FVector(0.0, 0.0, FireLightHeight));
		Light->SetIntensity(FireLightIntensity);
		Light->SetAttenuationRadius(FireLightRadius);
		Light->SetLightColor(FLinearColor(1.f, 0.55f, 0.2f));
		Light->SetCastShadows(false);
		Light->SetupAttachment(RootComponent);
		Light->RegisterComponent();
		Pieces.Components.Add(Light);
	}
	Drawn.Add(InTile, MoveTemp(Pieces));
}

void APlaceableVisuals::Remove(const FIntPoint& InTile)
{
	FPlaceablePieces Pieces;
	if (!Drawn.RemoveAndCopyValue(InTile, Pieces)) return;
	for (USceneComponent* Component : Pieces.Components)
	{
		if (!Component) continue;
		if (const auto* Primitive = Cast<UPrimitiveComponent>(Component)) TileOfComponent.Remove(Primitive);
		Component->DestroyComponent();
	}
}

UMaterialInstanceDynamic* APlaceableVisuals::GetMaterial(const FColor& InColor)
{
	auto& Material = Materials.FindOrAdd(InColor.DWColor());
	if (!Material)
	{
		auto* Base = LoadObject<UMaterialInterface>(nullptr, PlaceableShapes::MaterialPath);
		Material = Base ? UMaterialInstanceDynamic::Create(Base, this) : nullptr;
		if (Material) Material->SetVectorParameterValue(TEXT("Color"), FLinearColor(InColor));
	}
	return Material;
}
