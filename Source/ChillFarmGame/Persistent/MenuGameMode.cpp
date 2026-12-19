#include "MenuGameMode.h"

#include "MenuPlayerController.h"

AMenuGameMode::AMenuGameMode()
	: GameMap(FSoftObjectPath(TEXT("/Game/ChillFarmGame/Maps/CFG_TestMap.CFG_TestMap")))
{
	PlayerControllerClass = AMenuPlayerController::StaticClass();
	DefaultPawnClass = nullptr;
	HUDClass = nullptr;
}
