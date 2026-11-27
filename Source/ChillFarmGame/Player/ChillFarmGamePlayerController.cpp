#include "ChillFarmGamePlayerController.h"

#include "GameFramework/Pawn.h"
#include "Engine/World.h"
#include "Engine/LocalPlayer.h"
#include "Kismet/GameplayStatics.h"

#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputMappingContext.h"

#include "NiagaraFunctionLibrary.h"
#include "Blueprint/AIBlueprintHelperLibrary.h"

#include "CropGrowth.h"
#include "CropSubsystem.h"
#include "CropType.h"
#include "FarmerComponent.h"
#include "FarmerHudWidget.h"
#include "RadialMenuWidget.h"
#include "TileFarming.h"
#include "TileMutation.h"
#include "TileWorldSubsystem.h"

#define LOCTEXT_NAMESPACE "ChillFarmGamePlayerController"


DEFINE_LOG_CATEGORY(LogCFGPlayerController);


AChillFarmGamePlayerController::AChillFarmGamePlayerController()
{
	bShowMouseCursor = true;
	DefaultMouseCursor = EMouseCursor::Default;
	CachedDestination = FVector::ZeroVector;
	FollowTime = 0.f;

	Farmer = CreateDefaultSubobject<UFarmerComponent>(TEXT("Farmer"));
	ToolWheelClass = URadialMenuWidget::StaticClass();
	HudClass = UFarmerHudWidget::StaticClass();
}

void AChillFarmGamePlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (IsLocalController() && HudClass)
	{
		Hud = CreateWidget<UFarmerHudWidget>(this, HudClass);
		if (Hud) Hud->AddToViewport(0);
	}
}

void AChillFarmGamePlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Never leave the world in slow motion.
	if (bWheelOpen) SetWheelSlowMotion(false);
	Super::EndPlay(EndPlayReason);
}

void AChillFarmGamePlayerController::CreateFallbackInput()
{
	// The tool wheel works before its input assets exist: the actions that are not assigned are made
	// here, with their keys in a mapping context of their own. Assets assigned in the blueprint win.
	if (ToolWheelAction && WheelAimAction) return;

	FallbackMappingContext = NewObject<UInputMappingContext>(this, TEXT("IMC_FarmerFallback"));
	if (!ToolWheelAction)
	{
		ToolWheelAction = NewObject<UInputAction>(this, TEXT("IA_ToolWheel_Fallback"));
		ToolWheelAction->ValueType = EInputActionValueType::Boolean;
		FallbackMappingContext->MapKey(ToolWheelAction, EKeys::Tab);
		FallbackMappingContext->MapKey(ToolWheelAction, EKeys::Gamepad_LeftShoulder);
	}
	if (!WheelAimAction)
	{
		WheelAimAction = NewObject<UInputAction>(this, TEXT("IA_WheelAim_Fallback"));
		WheelAimAction->ValueType = EInputActionValueType::Axis2D;
		FallbackMappingContext->MapKey(WheelAimAction, EKeys::Gamepad_Right2D);
	}
}

void AChillFarmGamePlayerController::SetupInputComponent()
{
	// Set up gameplay key bindings
	Super::SetupInputComponent();

	CreateFallbackInput();

	// Add Input Mapping Context
	if ( auto Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()) )
	{
		Subsystem->AddMappingContext( DefaultMappingContext, 0 );
		if (FallbackMappingContext) Subsystem->AddMappingContext( FallbackMappingContext, 1 );
	}

	// Set up action bindings
	if ( auto EnhancedInputComponent = Cast<UEnhancedInputComponent>(InputComponent) )
	{
		// Setup mouse input events
		EnhancedInputComponent->BindAction( SetDestinationClickAction, ETriggerEvent::Started, this, &AChillFarmGamePlayerController::OnInputStarted );
		EnhancedInputComponent->BindAction( SetDestinationClickAction, ETriggerEvent::Triggered, this, &AChillFarmGamePlayerController::OnSetDestinationTriggered );
		EnhancedInputComponent->BindAction( SetDestinationClickAction, ETriggerEvent::Completed, this, &AChillFarmGamePlayerController::OnSetDestinationReleased );
		EnhancedInputComponent->BindAction( SetDestinationClickAction, ETriggerEvent::Canceled, this, &AChillFarmGamePlayerController::OnSetDestinationReleased );

		if (UseToolAction) EnhancedInputComponent->BindAction( UseToolAction, ETriggerEvent::Started, this, &AChillFarmGamePlayerController::OnUseTool );
		else UE_LOG(LogCFGPlayerController, Warning, TEXT("'%s' Has no UseToolAction, the farming tool is unavailable"), *GetNameSafe(this));

		EnhancedInputComponent->BindAction( ToolWheelAction, ETriggerEvent::Started, this, &AChillFarmGamePlayerController::OnToolWheelOpened );
		EnhancedInputComponent->BindAction( ToolWheelAction, ETriggerEvent::Completed, this, &AChillFarmGamePlayerController::OnToolWheelClosed );
		EnhancedInputComponent->BindAction( ToolWheelAction, ETriggerEvent::Canceled, this, &AChillFarmGamePlayerController::OnToolWheelClosed );
		EnhancedInputComponent->BindAction( WheelAimAction, ETriggerEvent::Triggered, this, &AChillFarmGamePlayerController::OnWheelAim );
		EnhancedInputComponent->BindAction( WheelAimAction, ETriggerEvent::Completed, this, &AChillFarmGamePlayerController::OnWheelAim );
	}
	else UE_LOG(LogCFGPlayerController, Error, TEXT("'%s' Failed to find EnhancedInputComponent"), *GetNameSafe(this));
}

void AChillFarmGamePlayerController::OnInputStarted()
{
	if (bWheelOpen) return;
	StopMovement();
}

// Triggered every frame when the input is held down
void AChillFarmGamePlayerController::OnSetDestinationTriggered()
{
	// The mouse aims the wheel while it is open; it does not walk.
	if (bWheelOpen) return;

	FollowTime += GetWorld()->GetDeltaSeconds();

	FHitResult Hit;
	auto bHitSuccessful = GetHitResultUnderCursor(ECollisionChannel::ECC_Visibility, true, Hit);

	// If we hit a surface, cache the location
	if (bHitSuccessful) CachedDestination = Hit.Location;

	// Move towards mouse pointer or touch
	auto ControlledPawn = GetPawn();
	if (!ControlledPawn) return;

	auto WorldDirection = (CachedDestination - ControlledPawn->GetActorLocation()).GetSafeNormal();
	ControlledPawn->AddMovementInput(WorldDirection, 1.0, false);
}

void AChillFarmGamePlayerController::OnSetDestinationReleased()
{
	if (bWheelOpen)
	{
		FollowTime = 0.f;
		return;
	}

	// If it was a short press
	if ( FollowTime <= ShortPressThreshold )
	{
		// We move there and spawn some particles
		UAIBlueprintHelperLibrary::SimpleMoveToLocation( this, CachedDestination );
		UNiagaraFunctionLibrary::SpawnSystemAtLocation( this, CursorPointEffect, CachedDestination, FRotator::ZeroRotator, FVector::OneVector, true, true, ENCPoolMethod::None, true );
	}
	else UE_LOG(LogTemp, Warning, TEXT("No MoveTo activated because FollowTime > ShortPressThreshold: FollowTime - %f, ShortPressThreshold - %f"), FollowTime, ShortPressThreshold)

	FollowTime = 0.f;
}

const FTileData* AChillFarmGamePlayerController::FindTileUnderCursor(FIntPoint& OutTile) const
{
	const auto* TileWorld = GetWorld() ? GetWorld()->GetSubsystem<UTileWorldSubsystem>() : nullptr;
	if (!TileWorld || !TileWorld->HasTiles()) return nullptr;

	FHitResult Hit;
	if (!GetHitResultUnderCursor(ECollisionChannel::ECC_Visibility, true, Hit)) return nullptr;

	// The hit is on the tile's top surface; nudge it down so a hit exactly on a level edge still
	// lands inside the tile below the cursor.
	return TileWorld->FindTileAt(Hit.Location - FVector(0.0, 0.0, 1.0), &OutTile);
}

bool AChillFarmGamePlayerController::IsInReach(const FIntPoint& InTile) const
{
	const auto* TileWorld = GetWorld() ? GetWorld()->GetSubsystem<UTileWorldSubsystem>() : nullptr;
	const APawn* ControlledPawn = GetPawn();
	FIntPoint Standing;
	if (!TileWorld || !ControlledPawn || !TileWorld->FindTileAt(ControlledPawn->GetActorLocation(), &Standing)) return false;

	const FIntPoint Delta = InTile - Standing;
	return FMath::Max(FMath::Abs(Delta.X), FMath::Abs(Delta.Y)) <= UseToolRange;
}

TileFarming::FFarmActionInput AChillFarmGamePlayerController::MakeActionInput(const FIntPoint& InTile, const FFarmToolSlot& InSlot) const
{
	const auto* Crops = GetWorld() ? GetWorld()->GetSubsystem<UCropSubsystem>() : nullptr;

	TileFarming::FFarmActionInput Input;
	Input.bHasCrop = Crops && Crops->HasCrop(InTile);
	Input.bCropRipe = Crops && Crops->CanHarvest(InTile);
	Input.bHasSeed = Crops && Farmer && InSlot.Tool == EFarmTool::Seeds && CropGrowth::IsPlantable(InSlot.Seed)
		&& Farmer->GetInventory().Has(EItemKind::Seed, InSlot.Seed);
	return Input;
}

void AChillFarmGamePlayerController::OnUseTool()
{
	if (bWheelOpen || !Farmer) return;

	FIntPoint Target;
	const FTileData* Tile = FindTileUnderCursor(Target);
	if (!Tile) return;

	if (!IsInReach(Target))
	{
		UE_LOG(LogCFGPlayerController, Verbose, TEXT("Tile (%d, %d) is out of reach"), Target.X, Target.Y);
		return;
	}

	const FFarmToolSlot Slot = Farmer->GetSelectedSlot();
	const TileFarming::EFarmAction Action = FarmTools::ActionFor(Slot.Tool, *Tile, MakeActionInput(Target, Slot));
	if (Action == TileFarming::EFarmAction::None) return;

	PerformFarmAction(Action, Target, Slot);
}

bool AChillFarmGamePlayerController::PerformFarmAction(TileFarming::EFarmAction InAction, const FIntPoint& InTile, const FFarmToolSlot& InSlot)
{
	auto* TileWorld = GetWorld() ? GetWorld()->GetSubsystem<UTileWorldSubsystem>() : nullptr;
	auto* Crops = GetWorld() ? GetWorld()->GetSubsystem<UCropSubsystem>() : nullptr;
	if (!Farmer || !TileWorld || !Crops || !TileWorld->HasTiles() || !IsInReach(InTile)) return false;

	const FTileData* Tile = TileWorld->GetGrid().FindTile(InTile);
	if (!Tile || !TileFarming::IsActionAllowed(InAction, *Tile, MakeActionInput(InTile, InSlot))) return false;

	if (!Farmer->CanAfford(InAction))
	{
		ShowMessage(LOCTEXT("TooTired", "Too tired. Time to sleep."));
		return false;
	}

	switch (InAction)
	{
		case TileFarming::EFarmAction::Harvest:
		{
			// The crop may be gone after the harvest; its type is an asset and stays.
			const FPlantedCrop* Crop = Crops->FindCrop(InTile);
			const UCropType* Type = Crop ? Crop->Type.Get() : nullptr;
			const int32 Yield = Type ? Crops->Harvest(InTile) : 0;
			if (Yield <= 0) return false;

			Farmer->AddItem(EItemKind::Produce, Type, Yield);
			ShowMessage(FText::Format(LOCTEXT("Harvested", "+{0} {1}"), FText::AsNumber(Yield), Type->DisplayName));
			UE_LOG(LogCFGPlayerController, Log, TEXT("Harvested %d x %s at (%d, %d)"), Yield, *Type->DisplayName.ToString(), InTile.X, InTile.Y);
			break;
		}
		case TileFarming::EFarmAction::Plant:
		{
			if (!InSlot.Seed || !Crops->Plant(InTile, *InSlot.Seed)) return false;
			Farmer->RemoveItem(EItemKind::Seed, InSlot.Seed, 1);
			break;
		}
		default:
		{
			FTileMutation Mutation;
			FTileChangeContext Context;
			Context.Source = ETileMutationSource::Gameplay;
			Context.Instigator = this;
			if (!TileFarming::MakeActionMutation(InAction, Mutation, Context.Step)) return false;
			if (TileWorld->MutateTile(InTile, Mutation, Context) == ETileField::None) return false;
			break;
		}
	}

	Farmer->SpendEnergy(InAction);
	return true;
}

void AChillFarmGamePlayerController::OnToolWheelOpened()
{
	if (bWheelOpen || !Farmer || !IsLocalController()) return;

	if (!ToolWheel)
	{
		ToolWheel = CreateWidget<URadialMenuWidget>(this, ToolWheelClass ? ToolWheelClass.Get() : URadialMenuWidget::StaticClass());
		if (!ToolWheel) return;
	}

	ToolWheelSlots = Farmer->GetToolSlots();
	TArray<FRadialMenuEntry> Entries;
	for (const FFarmToolSlot& Slot : ToolWheelSlots)
	{
		FRadialMenuEntry& Entry = Entries.AddDefaulted_GetRef();
		Entry.Description = FarmTools::GetToolDescription(Slot.Tool);
		if (Slot.Tool == EFarmTool::Seeds && Slot.Seed)
		{
			Entry.Label = Slot.Seed->DisplayName;
			Entry.Detail = FText::Format(LOCTEXT("SeedCount", "Seeds x{0}"), FText::AsNumber(Farmer->GetInventory().Count(EItemKind::Seed, Slot.Seed)));
		}
		else Entry.Label = FarmTools::GetToolName(Slot);
	}
	ToolWheel->SetEntries(Entries, ToolWheelSlots.IndexOfByKey(Farmer->GetSelectedSlot()));
	ToolWheel->SetTitle(LOCTEXT("ToolWheelTitle", "Tools"));
	ToolWheel->AddToViewport(10);

	// The wheel is aimed from the screen centre, so the cursor starts there and comes back afterwards.
	float MouseX = 0.f;
	float MouseY = 0.f;
	if (GetMousePosition(MouseX, MouseY)) CursorBeforeWheel = FVector2D(MouseX, MouseY);
	int32 ViewportX = 0;
	int32 ViewportY = 0;
	GetViewportSize(ViewportX, ViewportY);
	SetMouseLocation(ViewportX / 2, ViewportY / 2);

	// A walk already under way goes on in slow motion, like running while picking a weapon; only
	// starting a new one is blocked while the wheel is open.
	bWheelOpen = true;
	SetWheelSlowMotion(true);
}

void AChillFarmGamePlayerController::OnToolWheelClosed()
{
	if (!bWheelOpen) return;
	bWheelOpen = false;
	SetWheelSlowMotion(false);

	const int32 Chosen = ToolWheel ? ToolWheel->GetHighlighted() : INDEX_NONE;
	if (ToolWheel) ToolWheel->RemoveFromParent();
	SetMouseLocation(FMath::RoundToInt32(CursorBeforeWheel.X), FMath::RoundToInt32(CursorBeforeWheel.Y));

	if (Farmer && ToolWheelSlots.IsValidIndex(Chosen))
	{
		Farmer->SelectSlot(ToolWheelSlots[Chosen]);
		ShowMessage(FarmTools::GetToolName(Farmer->GetSelectedSlot()));
	}
	ToolWheelSlots.Reset();
}

void AChillFarmGamePlayerController::OnWheelAim(const FInputActionValue& InValue)
{
	if (bWheelOpen && ToolWheel) ToolWheel->SetStickAim(InValue.Get<FVector2D>());
}

void AChillFarmGamePlayerController::SetWheelSlowMotion(bool bInSlow)
{
	// Global dilation slows everything that runs on game time, the day clock included; the widgets
	// tick on real time and stay responsive.
	if (bInSlow)
	{
		TimeDilationBeforeWheel = UGameplayStatics::GetGlobalTimeDilation(this);
		UGameplayStatics::SetGlobalTimeDilation(this, TimeDilationBeforeWheel * WheelTimeDilation);
	}
	else UGameplayStatics::SetGlobalTimeDilation(this, TimeDilationBeforeWheel);
}

void AChillFarmGamePlayerController::ShowMessage(const FText& InMessage) const
{
	if (Hud) Hud->ShowMessage(InMessage);
}

#undef LOCTEXT_NAMESPACE
