#pragma once

#include "CoreMinimal.h"
#include "Data/PCGBasePointData.h"
#include "Metadata/PCGMetadata.h"
#include "Metadata/PCGMetadataAttributeTpl.h"

class UWorld;
struct FPCGContext;


// Names of the attributes the world fill nodes write, so graphs (and hand-made ones later) can filter on them.
namespace WorldFillAttributes
{
	// Tile Points: one point per tile.
	inline const FName TileX = TEXT("TileX");
	inline const FName TileY = TEXT("TileY");
	inline const FName Type = TEXT("Type");
	inline const FName Biome = TEXT("Biome");
	inline const FName Height = TEXT("Height");
	inline const FName Slope = TEXT("Slope");
	inline const FName Fertility = TEXT("Fertility");
	inline const FName Moisture = TEXT("Moisture");
	inline const FName Flags = TEXT("Flags");
	inline const FName WaterDistance = TEXT("WaterDistance");
	inline const FName RoadDistance = TEXT("RoadDistance");

	// Resource Points and Decoration Points: what the mesh spawner draws.
	inline const FName Mesh = TEXT("Mesh");
	inline const FName Material = TEXT("Material");
	inline const FName ResourceType = TEXT("ResourceType");
	inline const FName Variant = TEXT("Variant");
	inline const FName Layer = TEXT("Layer");

	// How much the wind moves the instance (WindResponse), packed into per-instance custom data 0.
	inline const FName Wind = TEXT("Wind");
}

namespace PCGWorldFill
{
	// The world the graph runs in, nullptr outside one.
	UWorld* GetWorld(const FPCGContext& InContext);

	// The cell being generated (the whole component's box when not partitioned).
	FBox GetBounds(const FPCGContext& InContext);

	// InNum points with a transform, a seed and a metadata entry each, ready for attributes.
	UPCGBasePointData* NewPoints(FPCGContext& InContext, int32 InNum);

	template <typename T>
	FPCGMetadataAttribute<T>* MakeAttribute(UPCGBasePointData& InData, FName InName, const T& InDefault = T{});
}


template <typename T>
FPCGMetadataAttribute<T>* PCGWorldFill::MakeAttribute(UPCGBasePointData& InData, FName InName, const T& InDefault)
{
	return InData.MutableMetadata()->FindOrCreateAttribute<T>(InName, InDefault, /*bAllowsInterpolation=*/false, /*bOverrideParent=*/false);
}
