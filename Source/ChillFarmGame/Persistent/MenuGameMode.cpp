#include "MenuGameMode.h"

#include "FarmSaveSubsystem.h"
#include "MenuPlayerController.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"

#if !UE_BUILD_SHIPPING
namespace MenuGameModePrivate
{
	// For runs without a mouse (see -CFGExecAfter in ChillFarmGame.cpp).
	FAutoConsoleCommandWithWorld ContinueCommand(
		TEXT("CFG.Menu.Continue"),
		TEXT("Opens the saved farm, as the menu's Continue plank does."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* InWorld)
		{
			const auto* Mode = InWorld ? InWorld->GetAuthGameMode<AMenuGameMode>() : nullptr;
			if (Mode) Mode->OpenGame(FString());
		}));
}
#endif // !UE_BUILD_SHIPPING

AMenuGameMode::AMenuGameMode()
	: GameMap(FSoftObjectPath(TEXT("/Game/ChillFarmGame/GenerationTest/GenerationTest.GenerationTest")))
{
	PlayerControllerClass = AMenuPlayerController::StaticClass();
	DefaultPawnClass = nullptr;
	HUDClass = nullptr;
}

void AMenuGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	// Before anything can put a farm into the menu's world.
	if (auto* Save = GetWorld()->GetSubsystem<UFarmSaveSubsystem>()) Save->SetReadOnly();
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
