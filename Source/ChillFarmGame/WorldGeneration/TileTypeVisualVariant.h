#pragma once

#include "CoreMinimal.h"
#include "TileVisualKey.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "TileTypeVisualVariant.generated.h"

// Represents a single variant of how an instance of the tile is visualized.
USTRUCT(BlueprintType)
struct FTileTypeVisualVariant
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere)
	ETileVisualPositionType VisualType = ETileVisualPositionType::Center;

	UPROPERTY(EditAnywhere)
	uint32 Rotation = 0;

	// Soft, like every art reference in the tile visuals: loading the data doesn't load the art.
	// ATileVisualGrid::RequestAssets loads it in the background before a world is generated; the
	// getters below load anything still missing on the spot (the editor, tests).
	UPROPERTY(EditAnywhere)
	TSoftObjectPtr<UStaticMesh> Mesh;

	UPROPERTY(EditAnywhere)
	TSoftObjectPtr<UMaterialInterface> Material;

	// Used instead of Material while the tile is watered. Empty means watered tiles look like dry ones.
	UPROPERTY(EditAnywhere)
	TSoftObjectPtr<UMaterialInterface> WateredMaterial;

	bool HasMesh() const { return !Mesh.IsNull(); }

	UStaticMesh* GetMesh() const { return Mesh.LoadSynchronous(); }

	UMaterialInterface* GetMaterial(bool bWatered) const
	{
		return bWatered && !WateredMaterial.IsNull() ? WateredMaterial.LoadSynchronous() : Material.LoadSynchronous();
	}

	// bInWithMesh false lists only the materials (the smooth terrain reads its colours from them).
	void GetAssetPaths(TArray<FSoftObjectPath>& OutPaths, bool bInWithMesh = true) const
	{
		for (const FSoftObjectPath& Path : { bInWithMesh ? Mesh.ToSoftObjectPath() : FSoftObjectPath(), Material.ToSoftObjectPath(), WateredMaterial.ToSoftObjectPath() })
		{
			if (!Path.IsNull()) OutPaths.AddUnique(Path);
		}
	}
};