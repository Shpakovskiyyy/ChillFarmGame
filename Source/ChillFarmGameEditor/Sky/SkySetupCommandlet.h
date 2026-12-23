#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "SkySetupCommandlet.generated.h"


// Puts the painted sky and weather (SkyShader.h) into M_SkyDome and M_PP_Toon:
//   UnrealEditor-Cmd.exe ChillFarmGame.uproject -run=SkySetup -AllowCommandletRendering
//
// Only the code of their Custom nodes changes (and the toon material gets the camera's position). Safe to
// run again. Run it with the editor closed.
UCLASS()
class USkySetupCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	USkySetupCommandlet();

	virtual int32 Main(const FString& Params) override;
};
