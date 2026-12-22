#include "MenuGameMode.h"

#include "MenuPlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"

AMenuGameMode::AMenuGameMode()
	: GameMap(FSoftObjectPath(TEXT("/Game/ChillFarmGame/Maps/CFG_TestMap.CFG_TestMap")))
{
	PlayerControllerClass = AMenuPlayerController::StaticClass();
	DefaultPawnClass = nullptr;
	HUDClass = nullptr;
}

void AMenuGameMode::OpenGame(const FString& InOptions) const
{
	const auto Map = GameMap.GetLongPackageName();
	UGameplayStatics::OpenLevel(this, FName(*Map), true, InOptions);
}

void AMenuGameMode::QuitGame(APlayerController* InController) const
{
	UKismetSystemLibrary::QuitGame(this, InController, EQuitPreference::Quit, false);
}
