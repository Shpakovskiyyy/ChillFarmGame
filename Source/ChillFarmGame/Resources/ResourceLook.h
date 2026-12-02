#pragma once

#include "CoreMinimal.h"
#include "ResourceType.h"

class UMaterialInterface;
class UStaticMesh;
struct FTileData;
struct FTileGridLayout;


// How one resource is drawn: the type's mesh for its variant when it has one, otherwise its
// placeholder engine shape, sized and tinted per type. Used by the PCG Resource Points node.
struct FResourceLook
{
	UStaticMesh* Mesh = nullptr;

	// Only set for placeholders (the tint); a real mesh keeps its own materials.
	UMaterialInterface* Material = nullptr;

	// The placeholder size; 1 for real meshes.
	FVector BaseScale = FVector::OneVector;
};

namespace ResourceLooks
{
	CHILLFARMGAME_API const TCHAR* GetPlaceholderMeshPath(EResourcePlaceholderShape InShape);

	// Loads the mesh if needed (game thread). Placeholder tints are made once per type id, outered to
	// InOuter and kept in InOutPlaceholderMaterials, which the caller holds as a UPROPERTY.
	CHILLFARMGAME_API FResourceLook Resolve(const UResourceTypeData& InType, uint8 InVariant, UObject& InOuter,
		TMap<FName, TObjectPtr<UMaterialInterface>>& InOutPlaceholderMaterials);

	// Where one resource is drawn: centred on its tile, standing on the surface whatever the mesh's
	// pivot, turned and scaled by its seed. InBaseScale is the look's BaseScale.
	CHILLFARMGAME_API FTransform MakeInstanceTransform(const FTileGridLayout& InLayout, const FTileData& InTile, const FTileResource& InResource,
		const FBox& InMeshBounds, const FVector& InBaseScale);
}
