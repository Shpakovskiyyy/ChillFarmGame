#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"

#include "MenuGameMode.generated.h"

// The game mode of the menu map: no pawn, no world generation, just the menu controller.
UCLASS(BlueprintType)
class CHILLFARMGAME_API AMenuGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AMenuGameMode();

	const TSoftObjectPtr<UWorld>& GetGameMap() const { return GameMap; }

protected:
	// The menu has no pawn and no player start.
	virtual void RestartPlayer(AController* NewPlayer) override {}

	// The map New Game and Continue open.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Menu")
	TSoftObjectPtr<UWorld> GameMap;
};
