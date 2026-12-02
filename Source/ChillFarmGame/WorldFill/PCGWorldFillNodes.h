#pragma once

#include "CoreMinimal.h"
#include "PCGSettings.h"
#include "PCGWorldFillNodes.generated.h"

class UDecorationSet;


// The PCG nodes that bring the tile world into a graph (WorldFilling.md, design point 4). Each reads
// the cell it generates for (the execution source's bounds) and takes every tile whose centre lies in
// it, so neighbouring cells never draw a tile twice.
//
// Tile Points and Resource Points read the live tile world and resources, so they run on the game
// thread and are never cached: the data they read changes without PCG knowing, and the world fill
// actor regenerates the cells it touched (see AWorldFillActor).


// One point per tile on the tile's surface (its centre, raised where it slopes), with the tile's data
// as attributes: TileX, TileY, Type, Biome, Height, Slope, Fertility, Moisture, Flags (ETileFlags),
// WaterDistance and RoadDistance (WorldFillRules::FTileSample).
UCLASS(BlueprintType, ClassGroup = (Procedural))
class CHILLFARMGAME_API UPCGTilePointsSettings : public UPCGSettings
{
	GENERATED_BODY()

public:
#if WITH_EDITOR
	virtual FName GetDefaultNodeName() const override { return TEXT("TilePoints"); }
	virtual FText GetDefaultNodeTitle() const override;
	virtual FText GetNodeTooltipText() const override;
	virtual EPCGSettingsType GetType() const override { return EPCGSettingsType::Spatial; }
#endif

protected:
	virtual TArray<FPCGPinProperties> InputPinProperties() const override { return {}; }
	virtual TArray<FPCGPinProperties> OutputPinProperties() const override;
	virtual FPCGElementPtr CreateElement() const override;

public:
	// Water tiles are left out unless this is set.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	bool bIncludeWater = false;
};


// One point per resource (UResourceSubsystem) in the cell, transformed as ResourceLooks places it,
// with Mesh and Material (soft object paths: the type's mesh for its variant, or its tinted placeholder
// shape), ResourceType and Variant. Blocking resources come out of the Blocking pin, the rest out of
// Passable, so each pin's spawner can set its own collision.
UCLASS(BlueprintType, ClassGroup = (Procedural))
class CHILLFARMGAME_API UPCGResourcePointsSettings : public UPCGSettings
{
	GENERATED_BODY()

public:
	static const FName BlockingLabel;
	static const FName PassableLabel;

#if WITH_EDITOR
	virtual FName GetDefaultNodeName() const override { return TEXT("ResourcePoints"); }
	virtual FText GetDefaultNodeTitle() const override;
	virtual FText GetNodeTooltipText() const override;
	virtual EPCGSettingsType GetType() const override { return EPCGSettingsType::Spatial; }
#endif

protected:
	virtual TArray<FPCGPinProperties> InputPinProperties() const override { return {}; }
	virtual TArray<FPCGPinProperties> OutputPinProperties() const override;
	virtual FPCGElementPtr CreateElement() const override;
};


// Scatters a decoration set over tile points (from Tile Points, filtered or not): per point, the
// layers that may grow on its tile place their instances (WorldFillRules::Scatter). Out come points
// with Mesh (a soft object path) and Layer (the layer's id), upright on the tile's surface.
UCLASS(BlueprintType, ClassGroup = (Procedural))
class CHILLFARMGAME_API UPCGDecorationPointsSettings : public UPCGSettings
{
	GENERATED_BODY()

public:
#if WITH_EDITOR
	virtual FName GetDefaultNodeName() const override { return TEXT("DecorationPoints"); }
	virtual FText GetDefaultNodeTitle() const override;
	virtual FText GetNodeTooltipText() const override;
	virtual EPCGSettingsType GetType() const override { return EPCGSettingsType::Spatial; }
#endif

	// The set to use, or the one in Project Settings > Game > World Fill when empty.
	const UDecorationSet* LoadDecorationSet() const;

protected:
	virtual TArray<FPCGPinProperties> InputPinProperties() const override;
	virtual TArray<FPCGPinProperties> OutputPinProperties() const override;
	virtual FPCGElementPtr CreateElement() const override;

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	TSoftObjectPtr<UDecorationSet> DecorationSet;
};
