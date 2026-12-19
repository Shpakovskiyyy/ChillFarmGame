#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"

#include "MenuPlayerController.generated.h"

class UMainMenuWidget;

// Shows a random background scene and the main menu, with the mouse free.
UCLASS()
class CHILLFARMGAME_API AMenuPlayerController : public APlayerController
{
	GENERATED_BODY()

protected:
	virtual void BeginPlay() override;

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Menu")
	TSubclassOf<UMainMenuWidget> MenuClass;

private:
	UPROPERTY(Transient)
	TObjectPtr<UMainMenuWidget> Menu;
};
