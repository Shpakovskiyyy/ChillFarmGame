#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "WindRules.h"
#include "WindSettings.generated.h"


// How the wind looks (Project Settings > Game > Wind). Read every frame, so changes show at once in
// play. The weather decides the speed and the day the direction; this decides what they look like.
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Wind"))
class CHILLFARMGAME_API UWindSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

public:
	UPROPERTY(Config, EditAnywhere, Category = "Wind", meta = (ShowOnlyInnerProperties))
	FWindTuning Tuning;
};
