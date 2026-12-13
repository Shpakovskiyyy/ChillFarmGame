#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "WindGustSetupCommandlet.generated.h"


// Makes M_WindGust, the brush of the painted wind lines (UWindGustComponent):
//   UnrealEditor-Cmd.exe ChillFarmGame.uproject -run=WindGustSetup
//
// Unlit, translucent and two-sided. It draws a ribbon up to its head with a soft tip, thins and fades it
// on exit, and gives it a ragged edge and a dry channel without any texture. MPC_Sky's LitTint dims it
// at night and under cloud. The per-line values come from custom primitive data.
//
// Safe to run again: the graph is rebuilt. Run it with the editor closed.
UCLASS()
class UWindGustSetupCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UWindGustSetupCommandlet();

	virtual int32 Main(const FString& Params) override;
};
