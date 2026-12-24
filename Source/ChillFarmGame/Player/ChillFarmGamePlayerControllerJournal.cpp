// The controller's part for the journal: one key opens it over the paused game, and its input while it is open.

#include "ChillFarmGamePlayerController.h"

#include "JournalWidget.h"

#include "EnhancedInputComponent.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "TimerManager.h"


bool AChillFarmGamePlayerController::IsJournalOpen() const
{
	return Journal && Journal->IsInViewport();
}

void AChillFarmGamePlayerController::OpenJournal(EJournalPage InPage)
{
	if (IsJournalOpen())
	{
		Journal->ShowPage(InPage);
		return;
	}
	if (IsWheelOpen() || !Farmer || !IsLocalController() || IsPaused()) return;

	if (!Journal)
	{
		auto* WidgetClass = JournalClass.LoadSynchronous();
		Journal = CreateWidget<UJournalWidget>(this, WidgetClass ? WidgetClass : UJournalWidget::StaticClass());
		if (!Journal) return;
	}
	if (!SetPause(true)) return;

	// What the mouse was in the middle of ends here; a path already clicked goes on afterwards.
	bUseHeld = false;
	GetWorldTimerManager().ClearTimer(TileWheelTimer);
	bWalkPressed = false;
	bCameraDragging = false;
	ApplyMoveCommand(MoveMachine.OnClickCancelled());
	// The pause swallows the release of a held key.
	MoveKeys = FVector2D::ZeroVector;
	bSprintHeld = false;
	SetAiming(false);

	Journal->ShowPage(InPage);
	Journal->AddToViewport(JournalViewportZOrder);
}

void AChillFarmGamePlayerController::CloseJournal()
{
	if (!IsJournalOpen()) return;
	Journal->RemoveFromParent();
	SetPause(false);
}

void AChillFarmGamePlayerController::OnJournalToggled()
{
	if (IsJournalOpen()) CloseJournal();
	else OpenJournal(Journal ? Journal->GetPage() : EJournalPage::Backpack);
}

void AChillFarmGamePlayerController::OnJournalPage(const FInputActionValue& InValue)
{
	const auto Value = InValue.Get<float>();
	if (IsJournalOpen() && !FMath::IsNearlyZero(Value)) Journal->TurnPages(Value > 0.f ? 1 : -1);
}

void AChillFarmGamePlayerController::OnJournalClick()
{
	if (IsJournalOpen()) Journal->Click();
}

void AChillFarmGamePlayerController::OnJournalScroll(const FInputActionValue& InValue)
{
	const auto Value = InValue.Get<float>();
	if (IsJournalOpen() && !FMath::IsNearlyZero(Value)) Journal->Scroll(Value > 0.f ? -1 : 1);
}

void AChillFarmGamePlayerController::OnJournalMoveAcross(const FInputActionValue& InValue)
{
	const auto Value = InValue.Get<float>();
	if (IsJournalOpen() && !FMath::IsNearlyZero(Value)) Journal->MoveSelection(FIntPoint(Value > 0.f ? 1 : -1, 0));
}

void AChillFarmGamePlayerController::OnJournalMoveDown(const FInputActionValue& InValue)
{
	const auto Value = InValue.Get<float>();
	if (IsJournalOpen() && !FMath::IsNearlyZero(Value)) Journal->MoveSelection(FIntPoint(0, Value > 0.f ? 1 : -1));
}

void AChillFarmGamePlayerController::CreateJournalInput(UInputMappingContext& InContext)
{
	// They work in the pause, and share keys with the game's own actions, which do not.
	auto MakeAction = [this, &InContext](TObjectPtr<UInputAction>& OutAction, const TCHAR* InName, EInputActionValueType InType, std::initializer_list<FKey> InKeys)
	{
		OutAction = NewObject<UInputAction>(this, InName);
		OutAction->ValueType = InType;
		OutAction->bTriggerWhenPaused = true;
		OutAction->bConsumeInput = false;
		for (const auto& Key : InKeys) InContext.MapKey(OutAction, Key);
	};
	MakeAction(JournalToggleAction, TEXT("IA_Journal"), EInputActionValueType::Boolean, { EKeys::J, EKeys::Gamepad_Special_Left });
	MakeAction(JournalCloseAction, TEXT("IA_JournalClose"), EInputActionValueType::Boolean, { EKeys::Escape, EKeys::Gamepad_FaceButton_Right });
	MakeAction(JournalPageAction, TEXT("IA_JournalPage"), EInputActionValueType::Axis1D, { EKeys::E, EKeys::Gamepad_RightShoulder });
	MakeAction(JournalMoveAcrossAction, TEXT("IA_JournalMoveAcross"), EInputActionValueType::Axis1D, { EKeys::Gamepad_DPad_Right, EKeys::Gamepad_LeftStick_Right });
	MakeAction(JournalMoveDownAction, TEXT("IA_JournalMoveDown"), EInputActionValueType::Axis1D, { EKeys::Gamepad_DPad_Down, EKeys::Gamepad_LeftStick_Down });
	auto MapBack = [&InContext](UInputAction* InAction, std::initializer_list<FKey> InKeys)
	{
		for (const auto& Key : InKeys) InContext.MapKey(InAction, Key).Modifiers.Add(NewObject<UInputModifierNegate>(&InContext));
	};
	MapBack(JournalPageAction, { EKeys::Q, EKeys::Gamepad_LeftShoulder });
	MapBack(JournalMoveAcrossAction, { EKeys::Gamepad_DPad_Left, EKeys::Gamepad_LeftStick_Left });
	MapBack(JournalMoveDownAction, { EKeys::Gamepad_DPad_Up, EKeys::Gamepad_LeftStick_Up });
	MakeAction(JournalClickAction, TEXT("IA_JournalClick"), EInputActionValueType::Boolean, { EKeys::LeftMouseButton });
	MakeAction(JournalScrollAction, TEXT("IA_JournalScroll"), EInputActionValueType::Axis1D, { EKeys::MouseWheelAxis });
}

void AChillFarmGamePlayerController::BindJournalInput(UEnhancedInputComponent& InInput)
{
	InInput.BindAction(JournalToggleAction, ETriggerEvent::Started, this, &AChillFarmGamePlayerController::OnJournalToggled);
	InInput.BindAction(JournalCloseAction, ETriggerEvent::Started, this, &AChillFarmGamePlayerController::CloseJournal);
	InInput.BindAction(JournalPageAction, ETriggerEvent::Started, this, &AChillFarmGamePlayerController::OnJournalPage);
	InInput.BindAction(JournalMoveAcrossAction, ETriggerEvent::Started, this, &AChillFarmGamePlayerController::OnJournalMoveAcross);
	InInput.BindAction(JournalMoveDownAction, ETriggerEvent::Started, this, &AChillFarmGamePlayerController::OnJournalMoveDown);
	InInput.BindAction(JournalClickAction, ETriggerEvent::Started, this, &AChillFarmGamePlayerController::OnJournalClick);
	InInput.BindAction(JournalScrollAction, ETriggerEvent::Triggered, this, &AChillFarmGamePlayerController::OnJournalScroll);
}
