#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "SeeThroughSetupCommandlet.generated.h"


// Puts the see-through mask (D39) into the assets, so its setup lives in source like the wind's:
//   UnrealEditor-Cmd.exe ChillFarmGame.uproject -run=SeeThroughSetup
//
// - MPC_World gets SeeThroughCamera, SeeThroughPawn, SeeThroughCursor and SeeThroughShape
//   (OcclusionRules), written every frame by the player controller; Reserved stays last.
// - M_ToonProp (trees, rocks, bushes, decoration, crops) and M_Terrain become Masked, with a Custom
//   node that dithers away what lies between the camera and the farmer (SeeThroughSetup).
//   -run=TerrainSetup rebuilds M_Terrain and adds the mask itself, so the two can run in any order.
//
// Safe to run again: the mask is added once, later runs only update its code. Run it with the editor closed.
UCLASS()
class USeeThroughSetupCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	USeeThroughSetupCommandlet();

	virtual int32 Main(const FString& Params) override;
};
