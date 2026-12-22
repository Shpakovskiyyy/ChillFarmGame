#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "SeeThroughSetupCommandlet.generated.h"


//   UnrealEditor-Cmd.exe ChillFarmGame.uproject -run=SeeThroughSetup
//
// Bakes crown-pad and wood data into the tree meshes and installs or upgrades the M_ToonProp mask
// that cuts the opening around the farmer, with its leaf rim. M_Terrain gets the plain opening (also set
// up by -run=TerrainSetup). MPC_World carries the controller's inputs with Reserved last.
// Both masks keep their full shadows.
//
// Safe to run again. Run with the editor closed.
UCLASS()
class USeeThroughSetupCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	USeeThroughSetupCommandlet();

	virtual int32 Main(const FString& Params) override;
};
