#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "HouseSetupCommandlet.generated.h"


// Makes M_HouseFade, the plain colour of a house the farmer can walk into (AWalkInHouse), which thins out pixel by
// pixel while a wall makes way for the camera:
//   UnrealEditor-Cmd.exe ChillFarmGame.uproject -run=HouseSetup
//
// Safe to run again: the graph is rebuilt. Run it with the editor closed.
UCLASS()
class UHouseSetupCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UHouseSetupCommandlet();

	virtual int32 Main(const FString& Params) override;
};
