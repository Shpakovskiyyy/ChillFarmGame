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
#include "NiagaraSystem.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Blueprint/AIBlueprintHelperLibrary.h"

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

	if (IsLocalController())
	{
		// The HUD is needed now; the rest loads in the background for later.
		UClass* HudWidgetClass = HudClass.LoadSynchronous();
		Hud = CreateWidget<UFarmerHudWidget>(this, HudWidgetClass ? HudWidgetClass : UFarmerHudWidget::StaticClass());
		if (Hud) Hud->AddToViewport(0);

		TArray<FSoftObjectPath> Paths;
		for (const FSoftObjectPath& Path : { ToolWheelClass.ToSoftObjectPath(), TileWheelClass.ToSoftObjectPath(), CursorPointEffect.ToSoftObjectPath() })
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

	const FShippingPayout& Payout = Farmer->GetLastNightPayout();
	TArray<FText> Lines;
	const UWeatherSubsystem* Weather = GetWorld() ? GetWorld()->GetSubsystem<UWeatherSubsystem>() : nullptr;
	if (Weather && Weather->HasSeed())
	{
		Lines.Add(FText::Format(LOCTEXT("WeatherToday", "Weather: {0}"), WeatherRules::DescribeDay(Weather->GetToday())));
	}
	for (const FItemStack& Stack : Payout.Sold)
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
	const bool bInReach = TileWorld && TileWorld->FindTileAt(InStation.GetActorLocation(), &StationTile) && IsInReach(StationTile);

	const FStationContext Context = InStation.MakeContext(Farmer);
	StationChoices = FarmStations::GetOptions(InStation.GetKind(), InStation.GetStallSeeds(), Context);
	TArray<FRadialMenuEntry> Entries;
	for (const FStationOption& Option : StationChoices)
	{
		FRadialMenuEntry& Entry = Entries.AddDefaulted_GetRef();
		Entry.Label = Option.Label;
		Entry.Detail = Option.Detail;
		Entry.bEnabled = bInReach && Option.bEnabled;
		Entry.Description = bInReach ? Option.Description : LOCTEXT("StationOutOfReachShort", "Out of reach: walk closer");
	}

	const FTileDescription Info = FarmStations::Describe(InStation.GetKind(), Context);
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

		if (UseToolAction)
		{
			EnhancedInputComponent->BindAction( UseToolAction, ETriggerEvent::Started, this, &AChillFarmGamePlayerController::OnUseToolPressed );
			EnhancedInputComponent->BindAction( UseToolAction, ETriggerEvent::Completed, this, &AChillFarmGamePlayerController::OnUseToolReleased );
			EnhancedInputComponent->BindAction( UseToolAction, ETriggerEvent::Canceled, this, &AChillFarmGamePlayerController::OnUseToolReleased );
		}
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
	if (IsWheelOpen()) return;
	StopMovement();
}

// Triggered every frame when the input is held down
void AChillFarmGamePlayerController::OnSetDestinationTriggered()
{
	// The mouse aims the wheel while it is open; it does not walk.
	if (IsWheelOpen()) return;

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
	if (IsWheelOpen())
	{
		FollowTime = 0.f;
		return;
	}

	// If it was a short press
	if ( FollowTime <= ShortPressThreshold )
	{
		// We move there and spawn some particles
		UAIBlueprintHelperLibrary::SimpleMoveToLocation( this, CachedDestination );
		UNiagaraFunctionLibrary::SpawnSystemAtLocation( this, CursorPointEffect.LoadSynchronous(), CachedDestination, FRotator::ZeroRotator, FVector::OneVector, true, true, ENCPoolMethod::None, true );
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

	if (OpenWheel == EOpenWheel::Tile) CloseTileWheel();
	else if (!IsWheelOpen()) OnUseTool();
}

void AChillFarmGamePlayerController::OnUseTool()
{
	if (IsWheelOpen() || !Farmer) return;

	// A tap on a station does its first choice: ship all, buy one, sleep.
	if (AFarmStation* Station = FindStationUnderCursor())
	{
		const TArray<FStationOption> Options = FarmStations::GetOptions(Station->GetKind(), Station->GetStallSeeds(), Station->MakeContext(Farmer));
		if (!Options.IsEmpty()) UseStation(*Station, Options[0]);
		return;
	}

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

	const FVector TileCenter = TileWorld->GetLayout().TileCenter(InTile, Tile->Height);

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

	// The swing stirs the plants around the tile for a moment.
	if (UWindSubsystem* Wind = GetWorld()->GetSubsystem<UWindSubsystem>()) Wind->AddToolPuff(TileCenter);
	return true;
}

void AChillFarmGamePlayerController::OnToolWheelOpened()
{
	if (IsWheelOpen() || bUseHeld || !Farmer || !IsLocalController()) return;

	if (!ToolWheel)
	{
		UClass* WheelClass = ToolWheelClass.LoadSynchronous();
		ToolWheel = CreateWidget<URadialMenuWidget>(this, WheelClass ? WheelClass : URadialMenuWidget::StaticClass());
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
	ToolWheel->SetInfo(LOCTEXT("ToolWheelTitle", "Tools"));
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
		UClass* WheelClass = TileWheelClass.LoadSynchronous();
		TileWheel = CreateWidget<URadialMenuWidget>(this, WheelClass ? WheelClass : URadialMenuWidget::StaticClass());
		if (!TileWheel) return;
	}

	WheelStation.Reset();
	if (AFarmStation* Station = FindStationUnderCursor())
	{
		OpenStationWheel(*Station);
		return;
	}

	const auto* Crops = GetWorld() ? GetWorld()->GetSubsystem<UCropSubsystem>() : nullptr;
	FIntPoint Target;
	const FTileData* Tile = FindTileUnderCursor(Target);
	if (!Tile || !Crops) return;

	// Every action the tile allows. Planting is asked with "any seed" and then offered once per
	// carried seed that can be planted.
	TArray<const UCropType*> Seeds;
	for (const UCropType* Crop : Farmer->GetInventory().GetSeedCrops())
	{
		if (CropGrowth::IsPlantable(Crop)) Seeds.Add(Crop);
	}
	TileFarming::FFarmActionInput Input = MakeActionInput(Target, FFarmToolSlot());
	Input.bHasSeed = !Seeds.IsEmpty();

	TileWheelTarget = Target;
	TileWheelChoices.Reset();
	for (const TileFarming::EFarmAction Action : TileFarming::GetAllowedActions(*Tile, Input))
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
	const bool bInReach = IsInReach(Target);
	TArray<FRadialMenuEntry> Entries;
	for (const FTileWheelChoice& Choice : TileWheelChoices)
	{
		FRadialMenuEntry& Entry = Entries.AddDefaulted_GetRef();
		const bool bAfford = Farmer->CanAfford(Choice.Action);
		Entry.bEnabled = bInReach && bAfford;
		Entry.Description = !bInReach ? LOCTEXT("OutOfReach", "Out of reach: walk closer")
			: !bAfford ? LOCTEXT("TooTiredShort", "Too tired")
			: FarmTools::GetToolDescription(Choice.Slot.Tool);

		const FText Cost = FText::Format(LOCTEXT("EnergyCost", "{0} energy"), FText::AsNumber(FMath::RoundToInt32(Farmer->GetEnergyCost(Choice.Action))));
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

	const UResourceSubsystem* ResourceWorld = GetWorld()->GetSubsystem<UResourceSubsystem>();
	const FTileDescription Info = TileInfo::Describe(*Tile, Crops->FindCrop(Target), ResourceWorld ? ResourceWorld->FindResource(Target) : nullptr);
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
	if (AFarmStation* Station = WheelStation.Get())
	{
		if (StationChoices.IsValidIndex(Chosen)) UseStation(*Station, StationChoices[Chosen]);
	}
	else if (TileWheelChoices.IsValidIndex(Chosen))
	{
		const FTileWheelChoice Choice = TileWheelChoices[Chosen];
		PerformFarmAction(Choice.Action, TileWheelTarget, Choice.Slot);
	}
	TileWheelChoices.Reset();
	StationChoices.Reset();
	WheelStation.Reset();
}

void AChillFarmGamePlayerController::OnWheelAim(const FInputActionValue& InValue)
{
	const FVector2D Aim = InValue.Get<FVector2D>();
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
	else UGameplayStatics::SetGlobalTimeDilation(this, TimeDilationBeforeWheel);
}

void AChillFarmGamePlayerController::ShowMessage(const FText& InMessage) const
{
	if (Hud) Hud->ShowMessage(InMessage);
}

#undef LOCTEXT_NAMESPACE
