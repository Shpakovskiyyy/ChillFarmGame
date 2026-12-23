#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"

#include "MenuPlayerController.generated.h"

class AMenuFarm;
class AMenuScene;
class AMenuSign;
class UMainMenuWidget;

// Shows the farm of the last save, or a random background scene without one, the title and the signpost menu, with the mouse free.
UCLASS()
class CHILLFARMGAME_API AMenuPlayerController : public APlayerController
{
	GENERATED_BODY()

protected:
	virtual void BeginPlay() override;

	// Shows the saved farm. Null when there is none to show.
	const AMenuScene* ShowFarm();
	void HandleFarmFinished(bool bInShown);

	// Spawns the signpost in front of the scene's camera, or of the current view without a scene.
	void SpawnSign(const AActor* InScene);

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Menu")
	TSubclassOf<UMainMenuWidget> MenuClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Menu")
	TSubclassOf<AMenuSign> SignClass;

	// How far in front of the scene camera the signpost stands, in centimetres.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Menu")
	float SignDistance = 450.f;

	// Where the middle of the signpost is on screen: -1 is the left or bottom edge, 1 the right or top.
	// Left of the middle, so the farmer stays clear.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Menu")
	FVector2D SignScreenPosition = FVector2D(-0.55, -0.15);

	// How much of the screen height the signpost takes, from its beam to its lowest plank.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Menu")
	float SignScreenHeight = 0.65f;

private:
	UPROPERTY(Transient)
	TObjectPtr<UMainMenuWidget> Menu;

	UPROPERTY(Transient)
	TObjectPtr<AMenuFarm> Farm;

	UPROPERTY(Transient)
	TObjectPtr<AMenuSign> Sign;
};
