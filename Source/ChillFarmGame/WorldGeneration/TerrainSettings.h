#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "TileTerrain.h"
#include "TerrainSettings.generated.h"

class UMaterialInterface;


// How the ground is drawn (Project Settings > Game > Terrain). Read when chunks are built: rebuild the
// map (or move away and back) to see a change.
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Terrain"))
class CHILLFARMGAME_API UTerrainSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UTerrainSettings();

	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	// True when the ground is drawn as the smooth terrain mesh, taking CFG.Terrain.Smooth into account.
	static bool UseSmoothTerrain();

public:
	// Draw the ground as one smooth mesh per chunk (TileTerrain). Off draws the tile, slope and cliff
	// pieces of the visual set as before. CFG.Terrain.Smooth 0/1 overrides it for a quick comparison.
	UPROPERTY(Config, EditAnywhere, Category = "Terrain")
	bool bSmoothTerrain = true;

	// Painted by vertex colour, with the puddles from UV1. Made by the TerrainSetup commandlet.
	UPROPERTY(Config, EditAnywhere, Category = "Terrain")
	TSoftObjectPtr<UMaterialInterface> TerrainMaterial;

	// The water's surface: shallow and deep colour from UV1.y (distance to the bank), foam where the
	// water over the ground is shallow (UV1.x). Made by the TerrainSetup commandlet.
	UPROPERTY(Config, EditAnywhere, Category = "Terrain")
	TSoftObjectPtr<UMaterialInterface> WaterMaterial;

	// The vector parameter of the tile materials that holds their colour; the terrain takes its
	// colours from there, so a tile type is still coloured in one place.
	UPROPERTY(Config, EditAnywhere, Category = "Terrain")
	FName ColorParameter = TEXT("Param");

	UPROPERTY(Config, EditAnywhere, Category = "Terrain", meta = (ShowOnlyInnerProperties))
	FTileTerrainShape Shape;
};
