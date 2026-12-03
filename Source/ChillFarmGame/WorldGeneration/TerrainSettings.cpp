#include "TerrainSettings.h"

#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"


namespace TerrainSettingsPrivate
{
	int32 SmoothOverride = -1;
	FAutoConsoleVariableRef CVarSmooth(
		TEXT("CFG.Terrain.Smooth"),
		SmoothOverride,
		TEXT("-1: Project Settings > Game > Terrain decides. 0: draw tile pieces. 1: draw the smooth terrain. Rebuild the map to see it."),
		ECVF_Default);
}


UTerrainSettings::UTerrainSettings()
{
	TerrainMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/ChillFarmGame/World/Materials/M_Terrain.M_Terrain")));
	WaterMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/ChillFarmGame/World/Materials/M_WaterSurface.M_WaterSurface")));
}

bool UTerrainSettings::UseSmoothTerrain()
{
	const int32 Override = TerrainSettingsPrivate::SmoothOverride;
	return Override >= 0 ? Override > 0 : GetDefault<UTerrainSettings>()->bSmoothTerrain;
}
