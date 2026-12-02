#include "ResourceLook.h"

#include "TileData.h"
#include "TileGridLayout.h"

#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"


const TCHAR* ResourceLooks::GetPlaceholderMeshPath(EResourcePlaceholderShape InShape)
{
	switch (InShape)
	{
		case EResourcePlaceholderShape::Sphere:   return TEXT("/Engine/BasicShapes/Sphere.Sphere");
		case EResourcePlaceholderShape::Cube:     return TEXT("/Engine/BasicShapes/Cube.Cube");
		case EResourcePlaceholderShape::Cylinder: return TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
		default:                                  return TEXT("/Engine/BasicShapes/Cone.Cone");
	}
}

FResourceLook ResourceLooks::Resolve(const UResourceTypeData& InType, uint8 InVariant, UObject& InOuter,
	TMap<FName, TObjectPtr<UMaterialInterface>>& InOutPlaceholderMaterials)
{
	FResourceLook Look;
	if (InType.Meshes.IsValidIndex(InVariant))
	{
		Look.Mesh = InType.Meshes[InVariant].LoadSynchronous();
		if (Look.Mesh) return Look;
	}

	// No mesh yet: the placeholder shape in the type's colour.
	Look.Mesh = LoadObject<UStaticMesh>(nullptr, GetPlaceholderMeshPath(InType.PlaceholderShape));
	Look.BaseScale = InType.PlaceholderSize;

	const FName Id = InType.GetResourceId();
	if (const TObjectPtr<UMaterialInterface>* Found = InOutPlaceholderMaterials.Find(Id))
	{
		Look.Material = *Found;
		return Look;
	}
	if (auto* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
	{
		// A readable name: PCG refers to the tint by its path.
		const FName Name = MakeUniqueObjectName(&InOuter, UMaterialInstanceDynamic::StaticClass(), *FString::Printf(TEXT("Placeholder_%s"), *Id.ToString()));
		UMaterialInstanceDynamic* Tinted = UMaterialInstanceDynamic::Create(Base, &InOuter, Name);
		Tinted->SetVectorParameterValue(TEXT("Color"), InType.PlaceholderColor);
		Look.Material = Tinted;
	}
	InOutPlaceholderMaterials.Add(Id, Look.Material);
	return Look;
}

FTransform ResourceLooks::MakeInstanceTransform(const FTileGridLayout& InLayout, const FTileData& InTile, const FTileResource& InResource,
	const FBox& InMeshBounds, const FVector& InBaseScale)
{
	FRandomStream Stream(InResource.Seed);
	const float Yaw = Stream.FRandRange(0.f, 360.f);
	const FVector2D Range = InResource.Type ? InResource.Type->ScaleRange : FVector2D(1.0, 1.0);
	const double Uniform = FMath::Lerp(FMath::Min(Range.X, Range.Y), FMath::Max(Range.X, Range.Y), static_cast<double>(Stream.FRand()));
	const FVector Scale = InBaseScale * Uniform;

	// The centre of the mesh's base on the centre of the tile's top, after the turn.
	const FQuat Rotation(FVector::UpVector, FMath::DegreesToRadians(Yaw));
	const FVector PivotToBase(-InMeshBounds.GetCenter().X * Scale.X, -InMeshBounds.GetCenter().Y * Scale.Y, -InMeshBounds.Min.Z * Scale.Z);
	const FVector Location = InLayout.TileCenter(InResource.Tile, InTile.Height) + Rotation.RotateVector(PivotToBase);
	return FTransform(Rotation, Location, Scale);
}
