#include "MenuPlayerController.h"

#include "MainMenuWidget.h"
#include "MenuScene.h"
#include "Blueprint/UserWidget.h"

DEFINE_LOG_CATEGORY_STATIC(LogMenuController, Log, Log)

void AMenuPlayerController::BeginPlay()
{
	Super::BeginPlay();
	if (!IsLocalController()) return;

	const auto* Scene = AMenuScene::ShowRandom(this, this);

	Menu = CreateWidget<UMainMenuWidget>(this, MenuClass ? MenuClass : TSubclassOf<UMainMenuWidget>(UMainMenuWidget::StaticClass()));
	Menu->AddToViewport();
	UE_LOG(LogMenuController, Log, TEXT("Menu shown over scene '%s', widget in viewport: %d"), *GetNameSafe(Scene), Menu->IsInViewport());

	SetInputMode(FInputModeUIOnly());
	bShowMouseCursor = true;
}
