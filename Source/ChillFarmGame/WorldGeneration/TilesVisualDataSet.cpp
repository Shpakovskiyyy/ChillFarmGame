#include "TilesVisualDataSet.h"

#include "Misc/EnumRange.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#define LOCTEXT_NAMESPACE "TilesVisualDataSet"


// The check used to live in the constructor. A constructor runs before the asset's properties are
// loaded (and for the class default object), so the map was always empty there and every tile type
// was reported as missing no matter what the asset contained.
#if WITH_EDITOR
EDataValidationResult UTilesVisualDataSet::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = CombineDataValidationResults(Super::IsDataValid(Context), EDataValidationResult::Valid);

	for (const ETileType TileType : TEnumRange<ETileType>())
	{
		const auto* VisualData = TileTypeVisuals.Find(TileType);
		if (!VisualData || !*VisualData)
		{
			Context.AddError(FText::Format(
				LOCTEXT("MissingTileTypeVisual", "Tile type {0} has no visual data, tiles of this type will not be drawn."),
				UEnum::GetDisplayValueAsText(TileType)));
			Result = EDataValidationResult::Invalid;
		}
	}

	if (SlopeOuterCornerMesh.IsNull() || SlopeInnerCornerMesh.IsNull())
	{
		Context.AddWarning(LOCTEXT("MissingSlopeCorners", "A slope corner mesh is empty: outer corners are drawn flat and inner corners from two edge pieces until one is set."));
	}

	return Result;
}
#endif

UStaticMesh* UTilesVisualDataSet::GetSlopeMesh(ETileSlopeShape InShape, FIntPoint& OutMeshFacing) const
{
	switch (InShape)
	{
		case ETileSlopeShape::Edge:
			OutMeshFacing = TileData::GetDirectionOffset(SlopeEdgeMeshRisesTowards);
			return SlopeEdgeMesh.LoadSynchronous();
		case ETileSlopeShape::OuterCorner:
			OutMeshFacing = TileData::GetCornerOffset(SlopeOuterCornerMeshRaisedCorner);
			return SlopeOuterCornerMesh.LoadSynchronous();
		case ETileSlopeShape::InnerCorner:
			OutMeshFacing = TileData::GetCornerOffset(SlopeInnerCornerMeshLowCorner);
			return SlopeInnerCornerMesh.LoadSynchronous();
		default:
			OutMeshFacing = FIntPoint::ZeroValue;
			return nullptr;
	}
}

void UTilesVisualDataSet::GetAssetPaths(TArray<FSoftObjectPath>& OutPaths, bool bInWithPieceMeshes) const
{
	for (const FSoftObjectPath& Path : { CliffMesh.ToSoftObjectPath(), CliffMaterial.ToSoftObjectPath() })
	{
		if (!Path.IsNull()) OutPaths.AddUnique(Path);
	}
	if (bInWithPieceMeshes)
	{
		for (const FSoftObjectPath& Path : { SlopeEdgeMesh.ToSoftObjectPath(), SlopeOuterCornerMesh.ToSoftObjectPath(), SlopeInnerCornerMesh.ToSoftObjectPath() })
		{
			if (!Path.IsNull()) OutPaths.AddUnique(Path);
		}
	}
	for (const TPair<ETileType, UTileTypeVisualData*>& Pair : TileTypeVisuals)
	{
		if (!Pair.Value) continue;
		for (const FTileTypeVisualVariant& Variant : Pair.Value->VisualsVariants) Variant.GetAssetPaths(OutPaths, bInWithPieceMeshes);
	}
}

#undef LOCTEXT_NAMESPACE
