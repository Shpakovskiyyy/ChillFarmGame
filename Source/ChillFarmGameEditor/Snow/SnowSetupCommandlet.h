#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "SnowSetupCommandlet.generated.h"


// Puts the snow cover into the assets, so the setup lives in source like the puddles (PuddleSetup):
//   UnrealEditor-Cmd.exe ChillFarmGame.uproject -run=SnowSetup -AllowCommandletRendering
//
// Adds snow cover to M_Terrain and M_ToonProp, gives the ground's snow thickness and dented prints, and makes
// the terrain trail mask and update pass. Run it after TerrainSetup, which rebuilds M_Terrain without snow.
// Safe to run again. Run it with the editor closed.
UCLASS()
class USnowSetupCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	USnowSetupCommandlet();

	virtual int32 Main(const FString& Params) override;
};
