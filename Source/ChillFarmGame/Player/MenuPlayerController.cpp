#include "MenuPlayerController.h"

#include "MainMenuWidget.h"
#include "MenuFarm.h"
#include "MenuGameMode.h"
#include "MenuScene.h"
#include "MenuSign.h"
#include "Blueprint/UserWidget.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"

DEFINE_LOG_CATEGORY_STATIC(LogMenuController, Log, Log)

namespace MenuPlayerControllerPrivate
{
	// From black to the finished farm.
	constexpr float FadeInSeconds = 0.8f;
}

void AMenuPlayerController::BeginPlay()
{
	Super::BeginPlay();
	if (!IsLocalController()) return;

	const auto* Scene = ShowFarm();
	if (!Scene) Scene = AMenuScene::ShowRandom(this, this);

	Menu = CreateWidget<UMainMenuWidget>(this, MenuClass ? MenuClass : TSubclassOf<UMainMenuWidget>(UMainMenuWidget::StaticClass()));
	Menu->AddToViewport();
	// The title must not take the clicks meant for the planks.
	Menu->SetVisibility(ESlateVisibility::HitTestInvisible);
	UE_LOG(LogMenuController, Log, TEXT("Menu shown over scene '%s', widget in viewport: %d"), *GetNameSafe(Scene), Menu->IsInViewport());

	SpawnSign(Scene);

	// The sign reads the mouse button itself, so the game has to get the input too.
	FInputModeGameAndUI Mode;
	Mode.SetHideCursorDuringCapture(false);
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(Mode);
	bShowMouseCursor = true;
}

const AMenuScene* AMenuPlayerController::ShowFarm()
{
	const auto* Mode = GetWorld()->GetAuthGameMode<AMenuGameMode>();
	Farm = Mode ? AMenuFarm::Start(*GetWorld(), Mode->GetGameMap()) : nullptr;
	if (!Farm) return nullptr;

	AMenuScene::HideAll(this);
	auto* Scene = Farm->GetScene();
	Scene->SetShown(true);
	SetViewTarget(Scene);

	// Black until the ground, the trees and the sky are there.
	if (PlayerCameraManager) PlayerCameraManager->SetManualCameraFade(1.f, FLinearColor::Black, false);
	Farm->OnFinished.BindUObject(this, &AMenuPlayerController::HandleFarmFinished);
	return Scene;
}

void AMenuPlayerController::HandleFarmFinished(bool bInShown)
{
	if (!bInShown)
	{
		if (Sign) Sign->Destroy();
		SpawnSign(AMenuScene::ShowRandom(this, this));
	}
	if (PlayerCameraManager) PlayerCameraManager->StartCameraFade(1.f, 0.f, MenuPlayerControllerPrivate::FadeInSeconds, FLinearColor::Black);
}

void AMenuPlayerController::SpawnSign(const AActor* InScene)
{
	FVector ViewLocation;
	FRotator ViewRotation;
	float FieldOfView = 90.f;
	float AspectRatio = 16.f / 9.f;
	const auto* Camera = InScene ? InScene->FindComponentByClass<UCameraComponent>() : nullptr;
	if (Camera)
	{
		ViewLocation = Camera->GetComponentLocation();
		ViewRotation = Camera->GetComponentRotation();
		FieldOfView = Camera->FieldOfView;
		AspectRatio = Camera->AspectRatio;
	}
	else
	{
		GetPlayerViewPoint(ViewLocation, ViewRotation);
	}

	// Half of what the camera sees at the sign's distance, so the sign keeps its place and size on screen
	// whatever the field of view.
	const float HalfWidth = SignDistance * FMath::Tan(FMath::DegreesToRadians(FieldOfView * 0.5f));
	const float HalfHeight = HalfWidth / AspectRatio;
	const float Scale = SignScreenHeight * 2.f * HalfHeight / AMenuSign::GetHeight();

	// Upright whatever the camera's pitch.
	const FRotator Facing(0.f, ViewRotation.Yaw, 0.f);
	const FVector Middle = ViewLocation + ViewRotation.Vector() * SignDistance
		+ FRotationMatrix(Facing).GetUnitAxis(EAxis::Y) * (SignScreenPosition.X * HalfWidth)
		+ FVector::UpVector * (SignScreenPosition.Y * HalfHeight);
	const FVector Location = Middle - FVector::UpVector * (AMenuSign::GetMiddleHeight() * Scale);
	FActorSpawnParameters Parameters;
	Parameters.Owner = this;
	Sign = GetWorld()->SpawnActor<AMenuSign>(SignClass ? SignClass : TSubclassOf<AMenuSign>(AMenuSign::StaticClass()),
		FTransform(Facing, Location, FVector(Scale)), Parameters);
	// So the sign ticks after this frame's input is processed.
	if (Sign) Sign->AddTickPrerequisiteActor(this);
}
