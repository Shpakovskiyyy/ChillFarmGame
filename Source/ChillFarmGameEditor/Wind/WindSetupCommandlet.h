#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "WindSetupCommandlet.generated.h"


// Puts the wind into the assets, so the setup lives in source like the PCG graphs (D35):
//   UnrealEditor-Cmd.exe ChillFarmGame.uproject -run=WindSetup
//
// - MPC_Sky gets Wind and WindDrift (SkyParameters). MPC_World (made on the first run) gets what
//   only the plants and the ground read: WindSway, WindGust, the puff slots and Ground
//   (WorldParameters). A run on assets from before the split moves those reads over. Both end with
//   the unused vector Reserved (CollectionReserved), kept last whatever is added.
// - M_SkyDome and M_PP_Toon drift their clouds by WindDrift (integrated on the CPU) instead of
//   Wind x Time, which jumped whenever the wind's speed changed.
// - M_ToonProp gets a world position offset scaled by per-instance custom data 0 (WindResponse).
//   Low plants bend above the base. Crowns and branch ends wobble around a downwind push.
// - The GenerationTest resource types and decoration layers get their wind responses.
//
// Safe to run again: what is there already is updated, not added twice. Run it with the editor closed.
UCLASS()
class UWindSetupCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UWindSetupCommandlet();

	virtual int32 Main(const FString& Params) override;
};
