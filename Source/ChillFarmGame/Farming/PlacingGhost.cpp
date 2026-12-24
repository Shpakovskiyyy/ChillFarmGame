#include "PlacingGhost.h"

#include "PlaceableShapes.h"
#include "PlaceableSubsystem.h"
#include "Scarecrow.h"
#include "Sprinklers.h"
#include "TileWorldSubsystem.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"


namespace PlacingGhostPrivate
{
	const TCHAR* const PlateMesh = TEXT("/Engine/BasicShapes/Cube.Cube");
	const FVector PlateScale(0.85, 0.85, 0.02);
	constexpr double PlateHeight = 3.0;

	TArray<FIntPoint> GetCovered(const UPlaceableType& InType, const FIntPoint& InTile, const FIntPoint& InGridSize)
	{
		if (InType.Kind == EPlaceableKind::Sprinkler) return Sprinklers::GetCovered(InTile, InType.Tier, InGridSize);

		TArray<FIntPoint> Covered;
		if (InType.Kind != EPlaceableKind::Scarecrow) return Covered;
		const FIntPoint Scarecrows[] = { InTile };
		for (int32 Y = -Scarecrow::Radius; Y <= Scarecrow::Radius; ++Y)
		{
			for (int32 X = -Scarecrow::Radius; X <= Scarecrow::Radius; ++X)
			{
				const auto Tile = InTile + FIntPoint(X, Y);
				if (Tile != InTile && Scarecrow::IsCovered(Tile, Scarecrows)) Covered.Add(Tile);
			}
		}
		return Covered;
	}
}


APlacingGhost::APlacingGhost()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetActorEnableCollision(false);
}

void APlacingGhost::Show(const UPlaceableSubsystem& InPlaceables, const UPlaceableType& InType, const FIntPoint& InTile, bool bInFits)
{
	using namespace PlacingGhostPrivate;

	const uint8 Mask = InPlaceables.GetFenceMask(InTile);
	if (ShownType == &InType && ShownTile == InTile && ShownMask == Mask && bShownFits == bInFits) return;

	const auto* Tiles = InPlaceables.GetTileWorld();
	const auto* Tile = Tiles ? Tiles->GetGrid().FindTile(InTile) : nullptr;
	if (!Tile)
	{
		Hide();
		return;
	}

	if (!FitsMaterial)
	{
		auto Make = [this](const FLinearColor& InColor)
		{
			auto* Base = LoadObject<UMaterialInterface>(nullptr, PlaceableShapes::MaterialPath);
			auto* Material = Base ? UMaterialInstanceDynamic::Create(Base, this) : nullptr;
			if (Material) Material->SetVectorParameterValue(TEXT("Color"), InColor);
			return Material;
		};
		FitsMaterial = Make(FLinearColor(0.15f, 0.8f, 0.2f));
		BlockedMaterial = Make(FLinearColor(0.85f, 0.1f, 0.08f));
		CoverMaterial = Make(FLinearColor(0.25f, 0.55f, 0.9f));
	}

	ShownType = &InType;
	ShownTile = InTile;
	ShownMask = Mask;
	bShownFits = bInFits;
	Used = 0;

	const auto Centre = Tiles->GetLayout().TileCenter(InTile, TileData::GetTopLevel(*Tile));
	const FRotator Turn(0.0, PlaceableShapes::GetYaw(InType, Mask), 0.0);
	for (const auto& Shape : PlaceableShapes::Get(InType, Mask, false))
	{
		TakeMesh(Shape.Mesh, FTransform(Turn + FRotator(0.0, Shape.Yaw, 0.0), Centre + Turn.RotateVector(Shape.Location), Shape.Scale), bInFits ? FitsMaterial : BlockedMaterial);
	}
	for (const auto& Covered : GetCovered(InType, InTile, Tiles->GetGrid().GetSize()))
	{
		const auto* CoveredTile = Tiles->GetGrid().FindTile(Covered);
		if (!CoveredTile) continue;
		const auto Location = Tiles->GetLayout().TileCenter(Covered, TileData::GetTopLevel(*CoveredTile)) + FVector(0.0, 0.0, PlateHeight);
		TakeMesh(PlateMesh, FTransform(FRotator::ZeroRotator, Location, PlateScale), CoverMaterial);
	}
	for (int32 Index = Used; Index < Pool.Num(); ++Index) Pool[Index]->SetVisibility(false);
}

void APlacingGhost::Hide()
{
	if (!ShownType) return;
	ShownType = nullptr;
	ShownTile = FIntPoint::NoneValue;
	for (UStaticMeshComponent* Mesh : Pool) Mesh->SetVisibility(false);
	Used = 0;
}

UStaticMeshComponent* APlacingGhost::TakeMesh(const TCHAR* InMesh, const FTransform& InTransform, UMaterialInstanceDynamic* InMaterial)
{
	if (!Pool.IsValidIndex(Used))
	{
		auto* Created = NewObject<UStaticMeshComponent>(this);
		Created->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Created->SetCanEverAffectNavigation(false);
		Created->SetCastShadow(false);
		Created->SetupAttachment(RootComponent);
		Created->RegisterComponent();
		Pool.Add(Created);
	}
	UStaticMeshComponent* Mesh = Pool[Used++];
	Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, InMesh));
	Mesh->SetMaterial(0, InMaterial);
	Mesh->SetWorldTransform(InTransform);
	Mesh->SetVisibility(true);
	return Mesh;
}
