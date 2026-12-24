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

	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;

	const TSoftObjectPtr<UWorld>& GetGameMap() const { return GameMap; }

	// Opens the game map with the given URL options.
	void OpenGame(const FString& InOptions) const;

	void QuitGame(APlayerController* InController) const;

protected:
	// The menu has no pawn and no player start.
	virtual void RestartPlayer(AController* NewPlayer) override {}

	// The map New Game and Continue open, and whose sky and ground the menu shows the saved farm with.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Menu")
	TSoftObjectPtr<UWorld> GameMap;
};
