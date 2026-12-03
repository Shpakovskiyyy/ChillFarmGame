#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "PuddleSetupCommandlet.generated.h"


// Puts the puddles into the assets, so the setup lives in source like the wind's (WindSetup):
//   UnrealEditor-Cmd.exe ChillFarmGame.uproject -run=PuddleSetup -AllowCommandletRendering
//
// - MPC_World gets TileGrid and Puddles (WorldParameters), Reserved kept last.
// - M_TileColor's base colour goes through a Custom node that draws the puddles: a tile's capacity and
//   dry sides come from per-instance custom data (TilePuddles), how full they are from Puddles.x.
//   Tiles without custom data (grass and every other type) read capacity 0 and draw as before.
//
// Safe to run again: the node's code is updated, not added twice. Run it with the editor closed.
UCLASS()
class UPuddleSetupCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UPuddleSetupCommandlet();

	virtual int32 Main(const FString& Params) override;
};
