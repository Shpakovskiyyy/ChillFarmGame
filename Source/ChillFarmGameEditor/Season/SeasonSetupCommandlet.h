#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "SeasonSetupCommandlet.generated.h"


// Puts the season's colours into the assets (SeasonColors):
//   UnrealEditor-Cmd.exe ChillFarmGame.uproject -run=SeasonSetup -AllowCommandletRendering
//
// Recolours the green of M_Terrain and M_ToonProp, under the snow. On props only what sways in the wind changes, so a
// green roof stays green, and evergreens are left out through their material instances (SeasonTint).
// Safe to run again. Run it with the editor closed. TerrainSetup rebuilds M_Terrain: run SnowSetup and this one after it.
UCLASS()
class USeasonSetupCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	USeasonSetupCommandlet();

	virtual int32 Main(const FString& Params) override;
};
