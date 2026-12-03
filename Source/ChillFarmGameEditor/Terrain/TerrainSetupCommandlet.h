#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "TerrainSetupCommandlet.generated.h"


// Makes the smooth terrain's materials, so their setup lives in source like the puddles' (PuddleSetup):
//   UnrealEditor-Cmd.exe ChillFarmGame.uproject -run=TerrainSetup
//
// M_Terrain (/Game/ChillFarmGame/World/Materials) is M_TileColor for a mesh instead of instances: the
// colour comes from the vertex colour (TileTerrain paints each vertex with its tile type's colour) and
// the puddles from UV1 (capacity, dry sides) instead of per-instance custom data, through the same
// puddle code. Lighting and bands come from the toon post-process, as for every other surface.
//
// M_WaterSurface is the water sheet's: shallow and deep colour from the bank distance (UV1.y) and foam
// where the water over the smooth ground is shallow (UV1.x), with M_Water's slow noise and broken ring.
//
// The graph is rebuilt on every run, so changes here reach the asset. Run it with the editor closed.
UCLASS()
class UTerrainSetupCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UTerrainSetupCommandlet();

	virtual int32 Main(const FString& Params) override;
};
