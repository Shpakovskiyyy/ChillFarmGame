#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "MoodSetupCommandlet.generated.h"


// Makes M_MoodGlow, the light of a firefly (USkyMoodComponent), and M_SkyLights, the northern lights and the rainbow
// on the sky controller's second dome:
//   UnrealEditor-Cmd.exe ChillFarmGame.uproject -run=MoodSetup
//
// The glow is unlit and opaque. Without a base colour the toon post process leaves it alone, so it stays bright at night.
//
// The sky lights are unlit and additive, and drawn from the view direction alone.
//
// Safe to run again: the graph is rebuilt. Run it with the editor closed.
UCLASS()
class UMoodSetupCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UMoodSetupCommandlet();

	virtual int32 Main(const FString& Params) override;
};
