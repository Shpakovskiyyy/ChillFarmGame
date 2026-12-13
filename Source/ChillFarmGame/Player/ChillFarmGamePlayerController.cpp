#include "ChillFarmGamePlayerController.h"

#include "GameFramework/Pawn.h"
#include "Engine/World.h"
#include "Engine/LocalPlayer.h"
#include "Kismet/GameplayStatics.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Engine/GameViewportClient.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"

#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"

#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Blueprint/AIBlueprintHelperLibrary.h"
#include "Navigation/PathFollowingComponent.h"

#include "CFGCollision.h"
#include "ChillFarmGameCharacter.h"
#include "OcclusionRules.h"
#include "SkyController.h"
#include "CropGrowth.h"
#include "CropSubsystem.h"
#include "CropType.h"
#include "DayCycleSubsystem.h"
#include "FarmerComponent.h"
#include "FarmerHudWidget.h"
#include "ResourceSubsystem.h"
#include "RadialMenuWidget.h"
#include "ShippingSubsystem.h"
#include "TileFarming.h"
#include "TileInfo.h"
#include "TileMutation.h"
#include "TileWorldSubsystem.h"
#include "WeatherSubsystem.h"
#include "WindSubsystem.h"

#define LOCTEXT_NAMESPACE "ChillFarmGamePlayerController"


DEFINE_LOG_CATEGORY(LogCFGPlayerController);


AChillFarmGamePlayerController::AChillFarmGamePlayerController()
{
	bShowMouseCursor = true;
	DefaultMouseCursor = EMouseCursor::Default;
	CachedDestination = FVector::ZeroVector;
	FollowTime = 0.f;

	Farmer = CreateDefaultSubobject<UFarmerComponent>(TEXT("Farmer"));
	ToolWheelClass = TSoftClassPtr<URadialMenuWidget>(URadialMenuWidget::StaticClass());
	TileWheelClass = TSoftClassPtr<URadialMenuWidget>(URadialMenuWidget::StaticClass());
	HudClass = TSoftClassPtr<UFarmerHudWidget>(UFarmerHudWidget::StaticClass());
}

void AChillFarmGamePlayerController::BeginPlay()
{
	Super::BeginPlay();

	MoveMachine = PlayerMoveRules::FMoveMachine(ShortPressThreshold);
	WorldCollection = LoadObject<UMaterialParameterCollection>(nullptr, WorldParameters::CollectionPath);

	if (IsLocalController())
	{
		// The HUD is needed now; the rest loads in the background for later.
		auto* HudWidgetClass = HudClass.LoadSynchronous();
		Hud = CreateWidget<UFarmerHudWidget>(this, HudWidgetClass ? HudWidgetClass : UFarmerHudWidget::StaticClass());
		if (Hud) Hud->AddToViewport(0);

		TArray<FSoftObjectPath> Paths;
		for (const auto& Path
			: { ToolWheelClass.ToSoftObjectPath(), TileWheelClass.ToSoftObjectPath(),
				CursorPointEffect.ToSoftObjectPath() })
		{
			if (!Path.IsNull()) Paths.AddUnique(Path);
		}
		if (!Paths.IsEmpty()) UiAssetsHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths);
	}

	if (auto* DayCycle = GetWorld() ? GetWorld()->GetSubsystem<UDayCycleSubsystem>() : nullptr)
	{
		DayCycle->OnDayStarted.AddUObject(this, &AChillFarmGamePlayerController::HandleDayStarted);
	}
}

void AChillFarmGamePlayerController::HandleDayStarted(int32 InDay)
{
	// The night has run by now: tell the player what the bin brought.
	if (!Hud || !Farmer) return;

	const auto& Payout = Farmer->GetLastNightPayout();
	TArray<FText> Lines;
	const auto* Weather = GetWorld() ? GetWorld()->GetSubsystem<UWeatherSubsystem>() : nullptr;
	if (Weather && Weather->HasSeed())
	{
		Lines.Add(FText::Format(LOCTEXT("WeatherToday", "Weather: {0}"), WeatherRules::DescribeDay(Weather->GetToday())));
	}
	for (const auto& Stack : Payout.Sold)
	{
		if (!Stack.Crop) continue;
		Lines.Add(FText::Format(LOCTEXT("SoldLine", "Sold {0} x {1}: {2}g"), FText::AsNumber(Stack.Count), Stack.Crop->DisplayName,
			FText::AsNumber(UShippingSubsystem::GetSellPrice(Stack.Kind, Stack.Crop) * Stack.Count)));
	}
	Lines.Add(Payout.Sold.IsEmpty() ? LOCTEXT("NothingSold", "Nothing was shipped") : FText::Format(LOCTEXT("Earned", "Earned {0}g"), FText::AsNumber(Payout.Total)));
	Lines.Add(FText::Format(LOCTEXT("MoneyNow", "Money: {0}g"), FText::AsNumber(Farmer->GetMoney())));
	Hud->ShowDaySummary(FText::Format(LOCTEXT("DayTitle", "Day {0}"), FText::AsNumber(InDay)), Lines);
}

AFarmStation* AChillFarmGamePlayerController::FindStationUnderCursor() const
{
	FHitResult Hit;
	if (!GetHitResultUnderCursor(ECollisionChannel::ECC_Visibility, true, Hit)) return nullptr;
	return Cast<AFarmStation>(Hit.GetActor());
}

bool AChillFarmGamePlayerController::UseStation(AFarmStation& InStation, const FStationOption& InOption)
{
	const auto* TileWorld = GetWorld() ? GetWorld()->GetSubsystem<UTileWorldSubsystem>() : nullptr;
	FIntPoint StationTile;
	if (!Farmer || !TileWorld || !TileWorld->FindTileAt(InStation.GetActorLocation(), &StationTile)) return false;

	if (!IsInReach(StationTile))
	{
		ShowMessage(LOCTEXT("StationOutOfReach", "Too far away: walk closer"));
		return false;
	}
	if (!InOption.bEnabled)
	{
		ShowMessage(InOption.Description);
		return false;
	}
	if (!FarmStations::Do(InOption, InStation.MakeContext(Farmer))) return false;

	switch (InOption.Verb)
	{
		case EStationVerb::ShipAll:
		case EStationVerb::Ship:
			ShowMessage(FText::Format(LOCTEXT("Shipped", "Shipped: {0}g tonight"), FText::AsNumber(InOption.Money)));
			break;
		case EStationVerb::Buy:
			ShowMessage(FText::Format(LOCTEXT("Bought", "+{0} {1} seeds"), FText::AsNumber(InOption.Count), InOption.Crop->DisplayName));
			break;
		case EStationVerb::Sleep:
			// The morning's summary says the rest.
			break;
	}
	return true;
}

void AChillFarmGamePlayerController::OpenStationWheel(AFarmStation& InStation)
{
	const auto* TileWorld = GetWorld() ? GetWorld()->GetSubsystem<UTileWorldSubsystem>() : nullptr;
	FIntPoint StationTile;
	const auto bInReach = TileWorld && TileWorld->FindTileAt(InStation.GetActorLocation(), &StationTile) && IsInReach(StationTile);

	const auto Context = InStation.MakeContext(Farmer);
	StationChoices = FarmStations::GetOptions(InStation.GetKind(), InStation.GetStallSeeds(), Context);
	TArray<FRadialMenuEntry> Entries;
	for (const auto& Option : StationChoices)
	{
		auto& Entry = Entries.AddDefaulted_GetRef();
		Entry.Label = Option.Label;
		Entry.Detail = Option.Detail;
		Entry.bEnabled = bInReach && Option.bEnabled;
		Entry.Description = bInReach ? Option.Description : LOCTEXT("StationOutOfReachShort", "Out of reach: walk closer");
	}

	const auto Info = FarmStations::Describe(InStation.GetKind(), Context);
	WheelStation = &InStation;
	TileWheel->SetEntries(Entries);
	TileWheel->SetInfo(Info.Title, Info.Lines);
	TileWheel->CenterOnCursor();
	TileWheel->AddToViewport(10);

	OpenWheel = EOpenWheel::Tile;
	SetWheelSlowMotion(true);
}

void AChillFarmGamePlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Never leave the world in slow motion.
	if (IsWheelOpen()) SetWheelSlowMotion(false);
	if (auto* DayCycle = GetWorld() ? GetWorld()->GetSubsystem<UDayCycleSubsystem>() : nullptr) DayCycle->OnDayStarted.RemoveAll(this);
	GetWorldTimerManager().ClearTimer(TileWheelTimer);
	Super::EndPlay(EndPlayReason);
}

void AChillFarmGamePlayerController::CreateFallbackInput()
{
	// The game plays before its input assets exist: the actions that are not assigned are made here,
	// with their keys in a mapping context of their own. Assets assigned in the blueprint win.
	auto MakeAction = [this](UInputAction*& InOutAction, const TCHAR* InName, EInputActionValueType InType) -> UInputAction*
	{
		if (InOutAction) return nullptr;
		if (!FallbackMappingContext) FallbackMappingContext = NewObject<UInputMappingContext>(this, TEXT("IMC_FarmerFallback"));
		InOutAction = NewObject<UInputAction>(this, InName);
		InOutAction->ValueType = InType;
		return InOutAction;
	};
	auto AddModifier = [](FEnhancedActionKeyMapping& InMapping, UInputModifier* InModifier) { InMapping.Modifiers.Add(InModifier); };

	if (auto* Action = MakeAction(ToolWheelAction, TEXT("IA_ToolWheel_Fallback"), EInputActionValueType::Boolean))
	{
		FallbackMappingContext->MapKey(Action, EKeys::Tab);
		FallbackMappingContext->MapKey(Action, EKeys::Gamepad_LeftShoulder);
	}
	if (auto* Action = MakeAction(WheelAimAction, TEXT("IA_WheelAim_Fallback"), EInputActionValueType::Axis2D))
	{
		FallbackMappingContext->MapKey(Action, EKeys::Gamepad_Right2D);
	}
	if (auto* Action = MakeAction(MoveAction, TEXT("IA_Move_Fallback"), EInputActionValueType::Axis2D))
	{
		// A key gives (1, 0, 0): D is +X as it is, A negated; W is swizzled to +Y, S swizzled and negated.
		FallbackMappingContext->MapKey(Action, EKeys::D);
		AddModifier(FallbackMappingContext->MapKey(Action, EKeys::A), NewObject<UInputModifierNegate>(FallbackMappingContext));
		AddModifier(FallbackMappingContext->MapKey(Action, EKeys::W), NewObject<UInputModifierSwizzleAxis>(FallbackMappingContext));
		auto& Back = FallbackMappingContext->MapKey(Action, EKeys::S);
		AddModifier(Back, NewObject<UInputModifierSwizzleAxis>(FallbackMappingContext));
		AddModifier(Back, NewObject<UInputModifierNegate>(FallbackMappingContext));
		// A dead zone, or a drifting stick would count as held keys and cancel every click path.
		AddModifier(FallbackMappingContext->MapKey(Action, EKeys::Gamepad_Left2D), NewObject<UInputModifierDeadZone>(FallbackMappingContext));
	}
	if (auto* Action = MakeAction(CameraZoomAction, TEXT("IA_CameraZoom_Fallback"), EInputActionValueType::Axis1D))
	{
		FallbackMappingContext->MapKey(Action, EKeys::MouseWheelAxis);
	}
	if (auto* Action = MakeAction(CameraStepAction, TEXT("IA_CameraStep_Fallback"), EInputActionValueType::Axis1D))
	{
		FallbackMappingContext->MapKey(Action, EKeys::E);
		AddModifier(FallbackMappingContext->MapKey(Action, EKeys::Q), NewObject<UInputModifierNegate>(FallbackMappingContext));
	}
	if (auto* Action = MakeAction(CameraDragAction, TEXT("IA_CameraDrag_Fallback"), EInputActionValueType::Boolean))
	{
		FallbackMappingContext->MapKey(Action, EKeys::MiddleMouseButton);
	}
	if (auto* Action = MakeAction(CameraLookAction, TEXT("IA_CameraLook_Fallback"), EInputActionValueType::Axis1D))
	{
		FallbackMappingContext->MapKey(Action, EKeys::MouseX);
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

		if (UseToolAction)
		{
			EnhancedInputComponent->BindAction( UseToolAction, ETriggerEvent::Started, this, &AChillFarmGamePlayerController::OnUseToolPressed );
			EnhancedInputComponent->BindAction( UseToolAction, ETriggerEvent::Completed, this, &AChillFarmGamePlayerController::OnUseToolReleased );
			EnhancedInputComponent->BindAction( UseToolAction, ETriggerEvent::Canceled, this, &AChillFarmGamePlayerController::OnUseToolReleased );
		}
		else
			{
				UE_LOG(LogCFGPlayerController, Warning, TEXT("'%s' Has no UseToolAction, the farming tool is unavailable"), *GetNameSafe(this));
			}

		EnhancedInputComponent->BindAction( ToolWheelAction, ETriggerEvent::Started, this, &AChillFarmGamePlayerController::OnToolWheelOpened );
		EnhancedInputComponent->BindAction( ToolWheelAction, ETriggerEvent::Completed, this, &AChillFarmGamePlayerController::OnToolWheelClosed );
		EnhancedInputComponent->BindAction( ToolWheelAction, ETriggerEvent::Canceled, this, &AChillFarmGamePlayerController::OnToolWheelClosed );
		EnhancedInputComponent->BindAction( WheelAimAction, ETriggerEvent::Triggered, this, &AChillFarmGamePlayerController::OnWheelAim );
		EnhancedInputComponent->BindAction( WheelAimAction, ETriggerEvent::Completed, this, &AChillFarmGamePlayerController::OnWheelAim );

		EnhancedInputComponent->BindAction( MoveAction, ETriggerEvent::Triggered, this, &AChillFarmGamePlayerController::OnMove );
		EnhancedInputComponent->BindAction( MoveAction, ETriggerEvent::Completed, this, &AChillFarmGamePlayerController::OnMoveCompleted );
		EnhancedInputComponent->BindAction( MoveAction, ETriggerEvent::Canceled, this, &AChillFarmGamePlayerController::OnMoveCompleted );
		EnhancedInputComponent->BindAction( CameraZoomAction, ETriggerEvent::Triggered, this, &AChillFarmGamePlayerController::OnCameraZoom );
		EnhancedInputComponent->BindAction( CameraStepAction, ETriggerEvent::Started, this, &AChillFarmGamePlayerController::OnCameraStep );
		EnhancedInputComponent->BindAction( CameraDragAction, ETriggerEvent::Started, this, &AChillFarmGamePlayerController::OnCameraDragStarted );
		EnhancedInputComponent->BindAction( CameraDragAction, ETriggerEvent::Completed, this, &AChillFarmGamePlayerController::OnCameraDragCompleted );
		EnhancedInputComponent->BindAction( CameraDragAction, ETriggerEvent::Canceled, this, &AChillFarmGamePlayerController::OnCameraDragCompleted );
		EnhancedInputComponent->BindAction( CameraLookAction, ETriggerEvent::Triggered, this, &AChillFarmGamePlayerController::OnCameraLook );
	}
	else
	{
		UE_LOG(LogCFGPlayerController, Error, TEXT("'%s' Failed to find EnhancedInputComponent"), *GetNameSafe(this));
	}
}

void AChillFarmGamePlayerController::PlayerTick(float DeltaTime)
{
	// Input is processed in here, so the handlers above have run when it returns.
	Super::PlayerTick(DeltaTime);

	CheckPathEnded();

	// The keys go through the machine every frame, so releasing them is noticed as well as pressing.
	ApplyMoveCommand(MoveMachine.OnKeys(IsWheelOpen() ? FVector2D::ZeroVector : MoveKeys));
	if (MoveMachine.GetMode() != PlayerMoveRules::EMoveMode::Direct) return;

	APawn* ControlledPawn = GetPawn();
	if (!ControlledPawn) return;

	const auto* FarmerCharacter = GetFarmerCharacter();
	const auto Yaw = FarmerCharacter ? FarmerCharacter->GetCameraYaw() : static_cast<float>(PlayerCameraManager ? PlayerCameraManager->GetCameraRotation().Yaw : 0.0);
	ControlledPawn->AddMovementInput(PlayerMoveRules::KeysToWorld(MoveKeys, Yaw), 1.f, false);
}

void AChillFarmGamePlayerController::UpdateCameraManager(float DeltaSeconds)
{
	Super::UpdateCameraManager(DeltaSeconds);

	// After the camera has moved this frame, so the hole does not trail it while it turns.
	UpdateSeeThrough();
}

void AChillFarmGamePlayerController::ApplyMoveCommand(const PlayerMoveRules::FMoveCommand& InCommand)
{
	if (InCommand.bStopPath)
	{
		// Abort only the path: the character keeps its speed, so walking on with the keys is seamless.
		if (auto* PathFollowing = FindComponentByClass<UPathFollowingComponent>())
		{
			if (PathFollowing->GetStatus() != EPathFollowingStatus::Idle)
			{
				PathFollowing->AbortMove(*this, FPathFollowingResultFlags::UserAbort | FPathFollowingResultFlags::ForcedScript);
			}
		}
	}
	if (!InCommand.bStartPath) return;

	UAIBlueprintHelperLibrary::SimpleMoveToLocation( this, CachedDestination );
	UNiagaraFunctionLibrary::SpawnSystemAtLocation( this, CursorPointEffect.LoadSynchronous(), CachedDestination, FRotator::ZeroRotator, FVector::OneVector, true, true, ENCPoolMethod::None, true );
}

void AChillFarmGamePlayerController::CheckPathEnded()
{
	if (MoveMachine.GetMode() != PlayerMoveRules::EMoveMode::Path) return;
	const auto* PathFollowing = FindComponentByClass<UPathFollowingComponent>();
	if (!PathFollowing || PathFollowing->GetStatus() == EPathFollowingStatus::Idle) MoveMachine.OnPathEnded();
}

void AChillFarmGamePlayerController::OnMove(const FInputActionValue& InValue)
{
	MoveKeys = InValue.Get<FVector2D>();
}

void AChillFarmGamePlayerController::OnMoveCompleted()
{
	MoveKeys = FVector2D::ZeroVector;
}

void AChillFarmGamePlayerController::OnCameraZoom(const FInputActionValue& InValue)
{
	if (IsWheelOpen()) return;
	if (auto* FarmerCharacter = GetFarmerCharacter()) FarmerCharacter->AddCameraZoom(InValue.Get<float>());
}

void AChillFarmGamePlayerController::OnCameraStep(const FInputActionValue& InValue)
{
	const auto Value = InValue.Get<float>();
	if (IsWheelOpen() || FMath::IsNearlyZero(Value)) return;
	if (auto* FarmerCharacter = GetFarmerCharacter()) FarmerCharacter->StepCameraYaw(Value > 0.f ? 1 : -1);
}

void AChillFarmGamePlayerController::OnCameraDragStarted()
{
	bCameraDragging = true;
}

void AChillFarmGamePlayerController::OnCameraDragCompleted()
{
	bCameraDragging = false;
}

void AChillFarmGamePlayerController::OnCameraLook(const FInputActionValue& InValue)
{
	if (!bCameraDragging || IsWheelOpen()) return;
	if (auto* FarmerCharacter = GetFarmerCharacter()) FarmerCharacter->DragCameraYaw(InValue.Get<float>());
}

AChillFarmGameCharacter* AChillFarmGamePlayerController::GetFarmerCharacter() const
{
	return Cast<AChillFarmGameCharacter>(GetPawn());
}

bool AChillFarmGamePlayerController::ClickAtScreen(const FVector2D& InPixel)
{
	FHitResult Hit;
	if (IsWheelOpen() || !GetHitResultAtScreenPosition(InPixel, GetGroundChannel(), true, Hit)) return false;
	CachedDestination = Hit.Location;
	ApplyMoveCommand(MoveMachine.OnClickStarted());
	ApplyMoveCommand(MoveMachine.OnClickReleased(0.f));
	return true;
}

ECollisionChannel AChillFarmGamePlayerController::GetGroundChannel() const
{
	// Only the tile world's terrain blocks the Ground channel. A map without one (a test map, the
	// default map) has ordinary floors, so it falls back to what is visible.
	const auto* TileWorld = GetWorld() ? GetWorld()->GetSubsystem<UTileWorldSubsystem>() : nullptr;
	return TileWorld && TileWorld->HasTiles() ? CFGCollision::Ground : ECC_Visibility;
}

bool AChillFarmGamePlayerController::GetGroundUnderCursor(FVector& OutLocation) const
{
	FHitResult Hit;
	if (!GetHitResultUnderCursor(GetGroundChannel(), true, Hit)) return false;
	OutLocation = Hit.Location;
	return true;
}

namespace
{
	TAutoConsoleVariable<int32> CVarSeeThrough(
		TEXT("CFG.SeeThrough.Enable"), 1,
		TEXT("1: crown pads open and tree wood and terrain partially fade around the farmer and cursor. ")
		TEXT("Loose leaves rim the farmer's opening. 0: off."));

	// A world position and one more value as a collection vector. The map is about a kilometre across,
	// well inside float precision.
	FLinearColor ToParameter(const FVector& InLocation, float InW)
	{
		return FLinearColor(static_cast<float>(InLocation.X), static_cast<float>(InLocation.Y), static_cast<float>(InLocation.Z), InW);
	}
}

void AChillFarmGamePlayerController::UpdateSeeThrough()
{
	if (!IsLocalController() || !WorldCollection || !GetWorld()) return;
	auto* Instance = GetWorld()->GetParameterCollectionInstance(WorldCollection);
	if (!Instance) return;

	const APawn* ControlledPawn = GetPawn();
	if (!ControlledPawn || !PlayerCameraManager || CVarSeeThrough.GetValueOnGameThread() == 0)
	{
		Instance->SetVectorParameterValue(OcclusionRules::CameraParameter, FLinearColor::Transparent);
		return;
	}

	auto Aspect = 16.f / 9.f;
	if (const auto* ViewingPlayer = GetLocalPlayer(); ViewingPlayer && ViewingPlayer->ViewportClient)
	{
		FVector2D Size;
		ViewingPlayer->ViewportClient->GetViewportSize(Size);
		if (Size.Y > 0.0) Aspect = static_cast<float>(Size.X / Size.Y);
	}
	const auto Fov = PlayerCameraManager->GetFOVAngle();

	// The cone aims at the middle of the farmer; the feet keep the ground under them from fading.
	const FVector Focus = ControlledPawn->GetActorLocation();
	float FeetZ = static_cast<float>(Focus.Z);
	if (const auto* PawnCharacter = Cast<ACharacter>(ControlledPawn)) FeetZ -= PawnCharacter->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();

	const auto Camera = PlayerCameraManager->GetCameraLocation();
	Instance->SetVectorParameterValue(OcclusionRules::CameraParameter, ToParameter(Camera, 1.f));
	Instance->SetVectorParameterValue(OcclusionRules::PawnParameter,
		ToParameter(Focus, OcclusionRules::TanForScreenFraction(SeeThroughScreenRadius, Fov, Aspect)));

	FVector Cursor;
	const auto ConeCursorRadius = SeeThroughScreenRadius > 0.f ? SeeThroughCursorRadius : 0.f;
	const auto bCursor = (ConeCursorRadius > 0.f || SeeThroughPadCursorRadius > 0.f || SeeThroughWoodCursorRadius > 0.f)
		&& !IsWheelOpen() && GetGroundUnderCursor(Cursor);
	Instance->SetVectorParameterValue(OcclusionRules::CursorParameter,
		bCursor ? ToParameter(Cursor, OcclusionRules::TanForScreenFraction(
			ConeCursorRadius, Fov, Aspect)) : FLinearColor::Transparent);

	Instance->SetVectorParameterValue(OcclusionRules::ShapeParameter, FLinearColor(SeeThroughSoftEdge, SeeThroughDepthSoft, FeetZ, SeeThroughMinOpacity));
	Instance->SetVectorParameterValue(OcclusionRules::PadViewParameter,
		ToParameter(PlayerCameraManager->GetCameraRotation().Vector(), SeeThroughPadOverlapShare));
	Instance->SetVectorParameterValue(OcclusionRules::PadShapeParameter, FLinearColor(
		OcclusionRules::TanForScreenFraction(SeeThroughPadPawnRadius, Fov, Aspect),
		bCursor ? OcclusionRules::TanForScreenFraction(SeeThroughPadCursorRadius, Fov, Aspect) : 0.f,
		OcclusionRules::TanForScreenFraction(SeeThroughPadTransitionWidth, Fov, Aspect), 0.f));
	Instance->SetVectorParameterValue(OcclusionRules::WoodShapeParameter, FLinearColor(
		OcclusionRules::TanForScreenFraction(SeeThroughWoodScreenRadius, Fov, Aspect),
		bCursor ? OcclusionRules::TanForScreenFraction(SeeThroughWoodCursorRadius, Fov, Aspect) : 0.f,
		SeeThroughWoodMinOpacity, SeeThroughWoodDepthSoft));
	Instance->SetVectorParameterValue(OcclusionRules::LeafShapeParameter, FLinearColor(
		SeeThroughLeafAmount, OcclusionRules::TanForScreenFraction(SeeThroughLeafLength, Fov, Aspect), 0.f, 0.f));
}

void AChillFarmGamePlayerController::OnInputStarted()
{
	FollowTime = 0.f;
	bClickFoundGround = false;
	if (IsWheelOpen()) return;
	bClickFoundGround = GetGroundUnderCursor(CachedDestination);
	ApplyMoveCommand(MoveMachine.OnClickStarted());
}

// Triggered every frame when the input is held down
void AChillFarmGamePlayerController::OnSetDestinationTriggered()
{
	// The mouse aims the wheel while it is open; it does not walk.
	if (IsWheelOpen()) return;

	FollowTime += GetWorld()->GetDeltaSeconds();

	// The ground under the cursor, through anything faded in front of it. Off the ground (the sky,
	// the void past the map) the last point found stays the target.
	bClickFoundGround |= GetGroundUnderCursor(CachedDestination);
	// Nothing to walk to yet: no follow either.
	if (!bClickFoundGround) return;

	ApplyMoveCommand(MoveMachine.OnClickHeld(FollowTime));
	if (MoveMachine.GetMode() != PlayerMoveRules::EMoveMode::FollowCursor) return;

	// Held: walk towards the cursor.
	APawn* ControlledPawn = GetPawn();
	if (!ControlledPawn) return;

	const FVector WorldDirection = (CachedDestination - ControlledPawn->GetActorLocation()).GetSafeNormal2D();
	ControlledPawn->AddMovementInput(WorldDirection, 1.0, false);
}

void AChillFarmGamePlayerController::OnSetDestinationReleased()
{
	// A click that ended over an open wheel, or never found ground, moves nothing, and a follow it
	// started ends: the next press starts afresh.
	if (IsWheelOpen() || !bClickFoundGround)
	{
		ApplyMoveCommand(MoveMachine.OnClickCancelled());
	}
	// A short press paths there; the end of a long one stops following.
	else
	{
		ApplyMoveCommand(MoveMachine.OnClickReleased(FollowTime));
	}

	FollowTime = 0.f;
	bClickFoundGround = false;
}

const FTileData* AChillFarmGamePlayerController::FindTileUnderCursor(FIntPoint& OutTile) const
{
	const auto* TileWorld = GetWorld() ? GetWorld()->GetSubsystem<UTileWorldSubsystem>() : nullptr;
	if (!TileWorld || !TileWorld->HasTiles()) return nullptr;

	// The ground, not a tree or rock in front of it (CFGCollision::Ground).
	FVector Ground;
	if (!GetGroundUnderCursor(Ground)) return nullptr;

	// The hit is on the tile's top surface; nudge it down so a hit exactly on a level edge still
	// lands inside the tile below the cursor.
	return TileWorld->FindTileAt(Ground - FVector(0.0, 0.0, 1.0), &OutTile);
}

bool AChillFarmGamePlayerController::IsInReach(const FIntPoint& InTile) const
{
	const auto* TileWorld = GetWorld() ? GetWorld()->GetSubsystem<UTileWorldSubsystem>() : nullptr;
	const APawn* ControlledPawn = GetPawn();
	FIntPoint Standing;
	if (!TileWorld || !ControlledPawn || !TileWorld->FindTileAt(ControlledPawn->GetActorLocation(), &Standing)) return false;

	const auto Delta = InTile - Standing;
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

void AChillFarmGamePlayerController::OnUseToolPressed()
{
	if (IsWheelOpen()) return;

	// Whether this is a tap or a hold is only known later: a hold opens the tile wheel, a release
	// before that uses the tool.
	bUseHeld = true;
	GetWorldTimerManager().SetTimer(TileWheelTimer, this, &AChillFarmGamePlayerController::OpenTileWheel, TileWheelHoldSeconds, false);
}

void AChillFarmGamePlayerController::OnUseToolReleased()
{
	if (!bUseHeld) return;
	bUseHeld = false;
	GetWorldTimerManager().ClearTimer(TileWheelTimer);

	if (OpenWheel == EOpenWheel::Tile)
	{
		CloseTileWheel();
	}
	else if (!IsWheelOpen())
	{
		OnUseTool();
	}
}

void AChillFarmGamePlayerController::OnUseTool()
{
	if (IsWheelOpen() || !Farmer) return;

	// A tap on a station does its first choice: ship all, buy one, sleep.
	if (auto* Station = FindStationUnderCursor())
	{
		const auto Options = FarmStations::GetOptions(Station->GetKind(), Station->GetStallSeeds(), Station->MakeContext(Farmer));
		if (!Options.IsEmpty()) UseStation(*Station, Options[0]);
		return;
	}

	FIntPoint Target;
	const auto* Tile = FindTileUnderCursor(Target);
	if (!Tile) return;

	if (!IsInReach(Target))
	{
		UE_LOG(LogCFGPlayerController, Verbose, TEXT("Tile (%d, %d) is out of reach"), Target.X, Target.Y);
		return;
	}

	const auto Slot = Farmer->GetSelectedSlot();
	const auto Action = FarmTools::ActionFor(Slot.Tool, *Tile, MakeActionInput(Target, Slot));
	if (Action == TileFarming::EFarmAction::None) return;

	PerformFarmAction(Action, Target, Slot);
}

bool AChillFarmGamePlayerController::PerformFarmAction(TileFarming::EFarmAction InAction, const FIntPoint& InTile, const FFarmToolSlot& InSlot)
{
	auto* TileWorld = GetWorld() ? GetWorld()->GetSubsystem<UTileWorldSubsystem>() : nullptr;
	auto* Crops = GetWorld() ? GetWorld()->GetSubsystem<UCropSubsystem>() : nullptr;
	if (!Farmer || !TileWorld || !Crops || !TileWorld->HasTiles() || !IsInReach(InTile)) return false;

	const auto* Tile = TileWorld->GetGrid().FindTile(InTile);
	if (!Tile || !TileFarming::IsActionAllowed(InAction, *Tile, MakeActionInput(InTile, InSlot))) return false;

	if (!Farmer->CanAfford(InAction))
	{
		ShowMessage(LOCTEXT("TooTired", "Too tired. Time to sleep."));
		return false;
	}

	const auto TileCenter = TileWorld->GetLayout().TileCenter(InTile, Tile->Height);

	switch (InAction)
	{
		case TileFarming::EFarmAction::Harvest:
		{
			// The crop may be gone after the harvest; its type is an asset and stays.
			const auto* Crop = Crops->FindCrop(InTile);
			const auto* Type = Crop ? Crop->Type.Get() : nullptr;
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
	if (auto* FarmerCharacter = Cast<AChillFarmGameCharacter>(GetPawn())) FarmerCharacter->PlayFarmAction(InAction);

	// The swing stirs the plants around the tile for a moment.
	if (auto* Wind = GetWorld()->GetSubsystem<UWindSubsystem>()) Wind->AddToolPuff(TileCenter);
	return true;
}

void AChillFarmGamePlayerController::OnToolWheelOpened()
{
	if (IsWheelOpen() || bUseHeld || !Farmer || !IsLocalController()) return;

	if (!ToolWheel)
	{
		auto* WheelClass = ToolWheelClass.LoadSynchronous();
		ToolWheel = CreateWidget<URadialMenuWidget>(this, WheelClass ? WheelClass : URadialMenuWidget::StaticClass());
		if (!ToolWheel) return;
	}

	ToolWheelSlots = Farmer->GetToolSlots();
	TArray<FRadialMenuEntry> Entries;
	for (const auto& Slot : ToolWheelSlots)
	{
		auto& Entry = Entries.AddDefaulted_GetRef();
		Entry.Description = FarmTools::GetToolDescription(Slot.Tool);
		if (Slot.Tool == EFarmTool::Seeds && Slot.Seed)
		{
			Entry.Label = Slot.Seed->DisplayName;
			Entry.Detail = FText::Format(LOCTEXT("SeedCount", "Seeds x{0}"), FText::AsNumber(Farmer->GetInventory().Count(EItemKind::Seed, Slot.Seed)));
		}
		else
		{
			Entry.Label = FarmTools::GetToolName(Slot);
		}
	}
	ToolWheel->SetEntries(Entries, ToolWheelSlots.IndexOfByKey(Farmer->GetSelectedSlot()));
	ToolWheel->SetInfo(LOCTEXT("ToolWheelTitle", "Tools"));
	ToolWheel->AddToViewport(10);

	// The wheel is aimed from the screen centre, so the cursor starts there and comes back afterwards.
	auto MouseX = 0.f;
	auto MouseY = 0.f;
	if (GetMousePosition(MouseX, MouseY)) CursorBeforeWheel = FVector2D(MouseX, MouseY);
	int32 ViewportX = 0;
	int32 ViewportY = 0;
	GetViewportSize(ViewportX, ViewportY);
	SetMouseLocation(ViewportX / 2, ViewportY / 2);

	// A walk already under way goes on in slow motion, like running while picking a weapon; only
	// starting a new one is blocked while the wheel is open.
	OpenWheel = EOpenWheel::Tools;
	SetWheelSlowMotion(true);
}

void AChillFarmGamePlayerController::OnToolWheelClosed()
{
	if (OpenWheel != EOpenWheel::Tools) return;
	OpenWheel = EOpenWheel::None;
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

void AChillFarmGamePlayerController::OpenTileWheel()
{
	if (!bUseHeld || IsWheelOpen() || !Farmer || !IsLocalController()) return;

	if (!TileWheel)
	{
		auto* WheelClass = TileWheelClass.LoadSynchronous();
		TileWheel = CreateWidget<URadialMenuWidget>(this, WheelClass ? WheelClass : URadialMenuWidget::StaticClass());
		if (!TileWheel) return;
	}

	WheelStation.Reset();
	if (auto* Station = FindStationUnderCursor())
	{
		OpenStationWheel(*Station);
		return;
	}

	const auto* Crops = GetWorld() ? GetWorld()->GetSubsystem<UCropSubsystem>() : nullptr;
	FIntPoint Target;
	const auto* Tile = FindTileUnderCursor(Target);
	if (!Tile || !Crops) return;

	// Every action the tile allows. Planting is asked with "any seed" and then offered once per
	// carried seed that can be planted.
	TArray<const UCropType*> Seeds;
	for (const auto* Crop : Farmer->GetInventory().GetSeedCrops()) if (CropGrowth::IsPlantable(Crop)) Seeds.Add(Crop);
	auto Input = MakeActionInput(Target, FFarmToolSlot());
	Input.bHasSeed = !Seeds.IsEmpty();

	TileWheelTarget = Target;
	TileWheelChoices.Reset();
	for (const auto Action : TileFarming::GetAllowedActions(*Tile, Input))
	{
		switch (Action)
		{
			case TileFarming::EFarmAction::Harvest: TileWheelChoices.Add({ Action, FFarmToolSlot::MakeTool(EFarmTool::Hand) }); break;
			case TileFarming::EFarmAction::Till:    TileWheelChoices.Add({ Action, FFarmToolSlot::MakeTool(EFarmTool::Hoe) }); break;
			case TileFarming::EFarmAction::Water:   TileWheelChoices.Add({ Action, FFarmToolSlot::MakeTool(EFarmTool::WateringCan) }); break;
			case TileFarming::EFarmAction::Plant:
				for (const UCropType* Seed : Seeds) TileWheelChoices.Add({ Action, FFarmToolSlot::MakeSeeds(Seed) });
				break;
			default: break;
		}
	}

	// Out of reach or too tired: the actions are still shown, greyed out, with the reason.
	const auto bInReach = IsInReach(Target);
	TArray<FRadialMenuEntry> Entries;
	for (const auto& Choice : TileWheelChoices)
	{
		auto& Entry = Entries.AddDefaulted_GetRef();
		const auto bAfford = Farmer->CanAfford(Choice.Action);
		Entry.bEnabled = bInReach && bAfford;
		Entry.Description = !bInReach ? LOCTEXT("OutOfReach", "Out of reach: walk closer")
			: !bAfford ? LOCTEXT("TooTiredShort", "Too tired")
			: FarmTools::GetToolDescription(Choice.Slot.Tool);

		const auto Cost = FText::Format(LOCTEXT("EnergyCost", "{0} energy"), FText::AsNumber(FMath::RoundToInt32(Farmer->GetEnergyCost(Choice.Action))));
		switch (Choice.Action)
		{
			case TileFarming::EFarmAction::Harvest: Entry.Label = LOCTEXT("Harvest", "Harvest"); Entry.Detail = Cost; break;
			case TileFarming::EFarmAction::Till:    Entry.Label = LOCTEXT("Till", "Till");       Entry.Detail = Cost; break;
			case TileFarming::EFarmAction::Water:   Entry.Label = LOCTEXT("Water", "Water");     Entry.Detail = Cost; break;
			case TileFarming::EFarmAction::Plant:
				Entry.Label = FText::Format(LOCTEXT("PlantSeed", "Plant {0}"), Choice.Slot.Seed->DisplayName);
				Entry.Detail = FText::Format(LOCTEXT("PlantDetail", "x{0}, {1}"),
					FText::AsNumber(Farmer->GetInventory().Count(EItemKind::Seed, Choice.Slot.Seed)), Cost);
				break;
			default: break;
		}
	}

	const auto* ResourceWorld = GetWorld()->GetSubsystem<UResourceSubsystem>();
	const auto Info = TileInfo::Describe(*Tile, Crops->FindCrop(Target), ResourceWorld ? ResourceWorld->FindResource(Target) : nullptr);
	TileWheel->SetEntries(Entries);
	TileWheel->SetInfo(Info.Title, Info.Lines);
	TileWheel->CenterOnCursor();
	TileWheel->AddToViewport(10);

	OpenWheel = EOpenWheel::Tile;
	SetWheelSlowMotion(true);
}

void AChillFarmGamePlayerController::CloseTileWheel()
{
	if (OpenWheel != EOpenWheel::Tile) return;
	OpenWheel = EOpenWheel::None;
	SetWheelSlowMotion(false);

	// Released over the middle (nothing highlighted) closes the wheel without doing anything.
	const int32 Chosen = TileWheel ? TileWheel->GetHighlighted() : INDEX_NONE;
	if (TileWheel) TileWheel->RemoveFromParent();
	if (auto* Station = WheelStation.Get())
	{
		if (StationChoices.IsValidIndex(Chosen)) UseStation(*Station, StationChoices[Chosen]);
	}
	else if (TileWheelChoices.IsValidIndex(Chosen))
	{
		const auto Choice = TileWheelChoices[Chosen];
		PerformFarmAction(Choice.Action, TileWheelTarget, Choice.Slot);
	}
	TileWheelChoices.Reset();
	StationChoices.Reset();
	WheelStation.Reset();
}

void AChillFarmGamePlayerController::OnWheelAim(const FInputActionValue& InValue)
{
	const auto Aim = InValue.Get<FVector2D>();
	if (OpenWheel == EOpenWheel::Tools && ToolWheel) ToolWheel->SetStickAim(Aim);
	if (OpenWheel == EOpenWheel::Tile && TileWheel) TileWheel->SetStickAim(Aim);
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
	else
	{
		UGameplayStatics::SetGlobalTimeDilation(this, TimeDilationBeforeWheel);
	}
}

void AChillFarmGamePlayerController::ShowMessage(const FText& InMessage) const
{
	if (Hud) Hud->ShowMessage(InMessage);
}

#undef LOCTEXT_NAMESPACE
