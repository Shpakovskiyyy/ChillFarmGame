#include "ChillFarmGamePlayerController.h"

#include "GameFramework/Pawn.h"
#include "Engine/World.h"
#include "Engine/LocalPlayer.h"
#include "Kismet/GameplayStatics.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/MeshComponent.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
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
#include "NavigationSystem.h"

#include "AbilitySystemComponent.h"

#include "AimDotWidget.h"
#include "AnimalSubsystem.h"
#include "BarnStation.h"
#include "BridgeStation.h"
#include "MarketStation.h"
#include "MineStation.h"
#include "MineSubsystem.h"
#include "CFGCollision.h"
#include "ClickTrace.h"
#include "ChillFarmGameCharacter.h"
#include "OcclusionRules.h"
#include "SkyController.h"
#include "CropGrowth.h"
#include "CropSubsystem.h"
#include "CropType.h"
#include "DateText.h"
#include "DayCycleSubsystem.h"
#include "FarmAnimal.h"
#include "FarmActions.h"
#include "FarmerAttributeSet.h"
#include "FarmerComponent.h"
#include "FieldNews.h"
#include "FarmerEffects.h"
#include "FarmerHudWidget.h"
#include "FarmItems.h"
#include "FarmlandRevert.h"
#include "FishingAbility.h"
#include "FishType.h"
#include "HenhouseStation.h"
#include "VillageLife.h"
#include "VillageLifeSubsystem.h"
#include "Village.h"
#include "VillageStation.h"
#include "ItemRules.h"
#include "ItemType.h"
#include "NightFrost.h"
#include "PlaceableType.h"
#include "ResourceSubsystem.h"
#include "RadialMenuWidget.h"
#include "TileFarming.h"
#include "TileInfo.h"
#include "TileWorldSubsystem.h"
#include "WeatherSubsystem.h"
#include "WildSubsystem.h"

#define LOCTEXT_NAMESPACE "ChillFarmGamePlayerController"


DEFINE_LOG_CATEGORY(LogCFGPlayerController);


AChillFarmGamePlayerController::AChillFarmGamePlayerController()
{
	bShowMouseCursor = true;
	DefaultMouseCursor = EMouseCursor::Default;
	CachedDestination = FVector::ZeroVector;
	FollowTime = 0.f;

	Farmer = CreateDefaultSubobject<UFarmerComponent>(TEXT("Farmer"));
	AbilitySystem = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystem"));
	FarmerAttributes = CreateDefaultSubobject<UFarmerAttributeSet>(TEXT("FarmerAttributes"));
	ToolWheelClass = TSoftClassPtr<URadialMenuWidget>(URadialMenuWidget::StaticClass());
	TileWheelClass = TSoftClassPtr<URadialMenuWidget>(URadialMenuWidget::StaticClass());
	HudClass = TSoftClassPtr<UFarmerHudWidget>(UFarmerHudWidget::StaticClass());
	AimDotClass = TSoftClassPtr<UAimDotWidget>(UAimDotWidget::StaticClass());
}

UAbilitySystemComponent* AChillFarmGamePlayerController::GetAbilitySystemComponent() const
{
	return AbilitySystem;
}

void AChillFarmGamePlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	AbilitySystem->InitAbilityActorInfo(this, GetPawn());
}

void AChillFarmGamePlayerController::OnUnPossess()
{
	Super::OnUnPossess();
	AbilitySystem->InitAbilityActorInfo(this, nullptr);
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
		auto* DotClass = AimDotClass.LoadSynchronous();
		AimDot = CreateWidget<UAimDotWidget>(this, DotClass ? DotClass : UAimDotWidget::StaticClass());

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
	// The night has run by now: tell the player what it brought.
	if (!Hud || !Farmer) return;

	TArray<FText> Lines;
	const auto* Weather = GetWorld() ? GetWorld()->GetSubsystem<UWeatherSubsystem>() : nullptr;
	if (Weather && Weather->HasSeed())
	{
		Lines.Add(FText::Format(LOCTEXT("WeatherToday", "Weather: {0}, {1} \u00B0C"), WeatherRules::DescribeDay(Weather->GetToday()),
			FText::AsNumber(Weather->GetTemperature())));
	}
	Lines.Append(Farmer->GetLastNight().GetLines());
	Lines.Add(FText::Format(LOCTEXT("MoneyNow", "Money: {0}g"), FText::AsNumber(Farmer->GetMoney())));
	const auto* DayCycle = GetWorld() ? GetWorld()->GetSubsystem<UDayCycleSubsystem>() : nullptr;
	if (const int32 Visits = DayCycle ? DayCycle->GetBirdVisits() : 0; Visits > 0)
	{
		Lines.Add(FText::Format(LOCTEXT("BirdsVisited", "Birds visited {0} {0}|plural(one=crop,other=crops)"), Visits));
	}
	if (const auto* CropWorld = GetWorld() ? GetWorld()->GetSubsystem<UCropSubsystem>() : nullptr)
	{
		const auto bFrostTonight = Weather && Weather->HasSeed() && Weather->IsFrostTonight();
		Lines.Append(NightFrost::GetNews(DayCycle ? DayCycle->GetFrostKills() : 0, CropWorld->GetKilledBy(0).Num(), bFrostTonight, InDay));
	}
	if (const auto* CropWorld = GetWorld() ? GetWorld()->GetSubsystem<UCropSubsystem>() : nullptr)
	{
		FFieldNews News;
		News.StormHits = DayCycle ? DayCycle->GetStormHits() : 0;
		News.Giants = DayCycle ? DayCycle->GetNewGiants() : 0;
		News.Pests = CropWorld->CountPests();
		News.Overripe = CropWorld->CountRipe(ECropRipeness::Overripe);
		News.Rotten = CropWorld->CountRipe(ECropRipeness::Rotten);
		News.HotDays = Weather && Weather->HasSeed() ? Weather->GetHotDays() : 0;
		Lines.Append(News.GetLines());
	}
	if (const auto* Animals = GetWorld() ? GetWorld()->GetSubsystem<UAnimalSubsystem>() : nullptr)
	{
		const auto& Night = Animals->GetLastNight();
		if (Night.Laid > 0) Lines.Add(FText::Format(LOCTEXT("EggsLaid", "Eggs in the nest: {0}"), FText::AsNumber(Animals->GetYard().Eggs)));
		if (Night.Hatched > 0) Lines.Add(LOCTEXT("Hatched", "A chick has hatched"));
		if (Night.Milk > 0) Lines.Add(FText::Format(LOCTEXT("MilkReady", "Milk in the tank: {0}"), FText::AsNumber(Animals->GetYard().Milk)));
		if (const int32 Wool = Animals->GetYard().GetWool(); Wool > 0) Lines.Add(FText::Format(LOCTEXT("WoolReady", "Wool to shear: {0}"), FText::AsNumber(Wool)));
		if (Night.Hungry > 0) Lines.Add(FText::Format(LOCTEXT("HungryAnimals", "Hungry animals: {0}. Buy feed"), FText::AsNumber(Night.Hungry)));
	}
	const auto* VillageWorld = GetWorld() ? GetWorld()->GetSubsystem<UVillageLifeSubsystem>() : nullptr;
	Lines.Append(VillageLife::GetNews(InDay, VillageWorld ? VillageWorld->GetLife().Residents : VillageSchedule::VillagerCount));
	if (Farmer->GetEnergy() < Farmer->GetMaxEnergy())
	{
		Lines.Add(FText::Format(LOCTEXT("ShortNight", "A short night: energy {0}"), FText::AsNumber(FMath::FloorToInt32(Farmer->GetEnergy()))));
	}
	if (Farmer->GetEffectHoursLeft(UFarmerEffect_Tired::StaticClass()) > 0.f) Lines.Add(LOCTEXT("WokeUpTired", "Up too late: tired until noon"));
	Hud->ShowDaySummary(FText::FromString(DateText::Format(InDay)), Lines);
}

AFarmStation* AChillFarmGamePlayerController::FindStationUnderCursor() const
{
	FHitResult Hit;
	if (!TraceThing(Hit)) return nullptr;
	return Cast<AFarmStation>(Hit.GetActor());
}

bool AChillFarmGamePlayerController::UseStation(AFarmStation& InStation, const FStationOption& InOption)
{
	if (!Farmer) return false;

	if (!IsInReach(InStation))
	{
		ShowMessage(LOCTEXT("StationOutOfReach", "Too far away: walk closer"));
		return false;
	}
	if (!InOption.bEnabled)
	{
		ShowMessage(InOption.Description);
		return false;
	}
	// Whoever is chatting turns to the farmer now.
	if (auto* Village = Cast<AVillage>(InStation.GetOwner())) Village->StopTalk(InStation.MakeContext(Farmer).Villager);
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
		case EStationVerb::Nap:
			ShowMessage(FText::Format(LOCTEXT("Napped", "Rested: energy {0}"), FText::AsNumber(FMath::FloorToInt32(Farmer->GetEnergy()))));
			break;
		case EStationVerb::Repair:
			ShowMessage(LOCTEXT("Repaired", "The hoe is as good as new"));
			break;
		case EStationVerb::Upgrade:
			ShowMessage(FText::Format(LOCTEXT("Upgraded", "{0}: level {1}"), FarmTools::GetToolName(FFarmToolSlot::MakeTool(InOption.Tool)),
				FText::AsNumber(Farmer->GetToolLevel(InOption.Tool))));
			break;
		case EStationVerb::UpgradeBackpack:
			ShowMessage(FText::Format(LOCTEXT("BackpackBought", "The backpack now carries {0}"), FText::AsNumber(FMath::RoundToInt32(Farmer->GetCarryCapacity()))));
			break;
		case EStationVerb::Craft:
			ShowMessage(FText::Format(LOCTEXT("Crafted", "+{0} {1}"), FText::AsNumber(InOption.Count), InOption.Label));
			break;
		case EStationVerb::Deposit:
		case EStationVerb::Withdraw:
			ShowMessage(FText::Format(LOCTEXT("SavingsNow", "Savings: {0}g"), FText::AsNumber(Farmer->GetAccounts().Savings)));
			break;
		case EStationVerb::Borrow:
		case EStationVerb::Repay:
			ShowMessage(FText::Format(LOCTEXT("DebtNow", "Debt: {0}g"), FText::AsNumber(Farmer->GetAccounts().Debt)));
			break;
		default:
		{
			auto Message = VillageStation::IsVillageVerb(InOption.Verb) ? VillageStation::GetMessage(InOption, InStation.MakeContext(Farmer)) : HenhouseStation::GetMessage(InOption);
			if (Message.IsEmpty()) Message = BarnStation::GetMessage(InOption);
			if (Message.IsEmpty()) Message = BridgeStation::GetMessage(InOption);
			if (Message.IsEmpty()) Message = MineStation::GetMessage(InOption, InStation.MakeContext(Farmer));
			if (Message.IsEmpty()) Message = MarketStation::GetMessage(InOption, InStation.MakeContext(Farmer));
			// Going down or up needs no words.
			if (Message.IsEmpty()) break;
			ShowMessage(Message);
			break;
		}
	}
	return true;
}

AFarmAnimal* AChillFarmGamePlayerController::FindAnimalUnderCursor() const
{
	FHitResult Hit;
	return TraceThing(Hit) ? Cast<AFarmAnimal>(Hit.GetActor()) : nullptr;
}

void AChillFarmGamePlayerController::CastRod(const FIntPoint& InTile)
{
	auto* Rod = UFishingAbility::Find(*Farmer);
	if (!Rod) return;

	if (!Rod->OnNews.IsBoundToObject(this)) Rod->OnNews.AddUObject(this, &AChillFarmGamePlayerController::HandleFishingNews);
	switch (Rod->StartCast(InTile, FarmItems::GetFish()))
	{
		case EFishingStart::Cast:     ShowMessage(LOCTEXT("RodCast", "Wait for a bite")); break;
		case EFishingStart::NoFish:   ShowMessage(LOCTEXT("NoFishHere", "No fish live here")); break;
		case EFishingStart::TooTired: ShowMessage(DescribeBlock(EFarmActionBlock::TooTired)); break;
		default:                      break;
	}
}

void AChillFarmGamePlayerController::HandleFishingNews(const FFishingNews& InNews)
{
	switch (InNews.Kind)
	{
		case EFishingNews::Bite:     ShowMessage(LOCTEXT("Bite", "A bite!")); return;
		case EFishingNews::GotAway:  ShowMessage(LOCTEXT("GotAway", "It got away. The line is still out")); return;
		case EFishingNews::PulledIn: ShowMessage(LOCTEXT("PulledIn", "The line is in")); return;
		case EFishingNews::Caught:   break;
	}

	const auto Format = InNews.bTrophy ? LOCTEXT("CaughtTrophy", "+1 {0}, {1} cm. A trophy!")
		: InNews.bBiggest ? LOCTEXT("CaughtBiggest", "+1 {0}, {1} cm. Your biggest yet")
		: LOCTEXT("Caught", "+1 {0}, {1} cm");
	ShowMessage(FText::Format(Format, InNews.Fish->DisplayName, FText::AsNumber(InNews.Cm)));
	if (InNews.bLevelUp) ShowMessage(FText::Format(LOCTEXT("LevelUp", "Level {0}!"), FText::AsNumber(Farmer->GetLevel())));
}

bool AChillFarmGamePlayerController::TapStation(AFarmStation& InStation)
{
	// The first choice: ship all, buy one, sleep.
	const auto Options = FarmStations::GetOptions(InStation.GetKind(), InStation.GetStallSeeds(), InStation.MakeContext(Farmer));
	return !Options.IsEmpty() && UseStation(InStation, Options[0]);
}

void AChillFarmGamePlayerController::OpenStationWheel(AFarmStation& InStation)
{
	const auto bInReach = IsInReach(InStation);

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
	ShowTileWheel();
}

void AChillFarmGamePlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CloseJournal();
	SetAiming(false);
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
	if (auto* Action = MakeAction(SprintAction, TEXT("IA_Sprint_Fallback"), EInputActionValueType::Boolean))
	{
		FallbackMappingContext->MapKey(Action, EKeys::LeftShift);
		FallbackMappingContext->MapKey(Action, EKeys::Gamepad_LeftThumbstick);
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
	if (auto* Action = MakeAction(CameraPitchAction, TEXT("IA_CameraPitch_Fallback"), EInputActionValueType::Axis1D))
	{
		FallbackMappingContext->MapKey(Action, EKeys::MouseY);
	}

	if (!FallbackMappingContext) FallbackMappingContext = NewObject<UInputMappingContext>(this, TEXT("IMC_FarmerFallback"));
	CreateJournalInput(*FallbackMappingContext);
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
		EnhancedInputComponent->BindAction( SprintAction, ETriggerEvent::Started, this, &AChillFarmGamePlayerController::OnSprintStarted );
		EnhancedInputComponent->BindAction( SprintAction, ETriggerEvent::Completed, this, &AChillFarmGamePlayerController::OnSprintCompleted );
		EnhancedInputComponent->BindAction( SprintAction, ETriggerEvent::Canceled, this, &AChillFarmGamePlayerController::OnSprintCompleted );
		EnhancedInputComponent->BindAction( CameraZoomAction, ETriggerEvent::Triggered, this, &AChillFarmGamePlayerController::OnCameraZoom );
		EnhancedInputComponent->BindAction( CameraStepAction, ETriggerEvent::Started, this, &AChillFarmGamePlayerController::OnCameraStep );
		EnhancedInputComponent->BindAction( CameraDragAction, ETriggerEvent::Started, this, &AChillFarmGamePlayerController::OnCameraDragStarted );
		EnhancedInputComponent->BindAction( CameraDragAction, ETriggerEvent::Completed, this, &AChillFarmGamePlayerController::OnCameraDragCompleted );
		EnhancedInputComponent->BindAction( CameraDragAction, ETriggerEvent::Canceled, this, &AChillFarmGamePlayerController::OnCameraDragCompleted );
		EnhancedInputComponent->BindAction( CameraLookAction, ETriggerEvent::Triggered, this, &AChillFarmGamePlayerController::OnCameraLook );
		EnhancedInputComponent->BindAction(CameraPitchAction, ETriggerEvent::Triggered, this,
			&AChillFarmGamePlayerController::OnCameraPitch);
		BindJournalInput(*EnhancedInputComponent);
	}
	else
	{
		UE_LOG(LogCFGPlayerController, Error, TEXT("'%s' Failed to find EnhancedInputComponent"), *GetNameSafe(this));
	}
}

void AChillFarmGamePlayerController::PlayerTick(float DeltaTime)
{
	UpdateCameraInput();

	// Input is processed in here, so the handlers above have run when it returns.
	Super::PlayerTick(DeltaTime);

	CheckPathEnded();
	UpdateSprint(DeltaTime);
	UpdatePathSteps();
	UpdatePlacingGhost();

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

void AChillFarmGamePlayerController::UpdateHiddenComponents(const FVector& ViewLocation,
	TSet<FPrimitiveComponentId>& HiddenComponents)
{
	Super::UpdateHiddenComponents(ViewLocation, HiddenComponents);

	// Use the actual swept camera position. Hide the body and pack only in this player's view.
	const auto* FarmerCharacter = GetFarmerCharacter();
	if (!FarmerCharacter || FarmerCharacter->GetShoulderWeight() <= 0.f) return;
	constexpr double ShoulderMeshHideDistanceCm = 235.0;
	if (FVector::DistSquared(ViewLocation, FarmerCharacter->GetActorLocation())
		> FMath::Square(ShoulderMeshHideDistanceCm))
	{
		return;
	}

	TInlineComponentArray<UMeshComponent*> Meshes;
	FarmerCharacter->GetComponents(Meshes);
	for (const auto* Mesh : Meshes) HiddenComponents.Add(Mesh->GetPrimitiveSceneId());
}

namespace
{
	bool CanPositionCursor(const UWorld* InWorld)
	{
		if (!FSlateApplication::IsInitialized() || FSlateApplication::Get().IsRenderingOffScreen()) return false;
		const auto* Client = InWorld ? InWorld->GetGameViewport() : nullptr;
		const auto* Viewport = Client ? Client->Viewport : nullptr;
		return Viewport && Viewport->HasFocus() && Viewport->IsForegroundWindow();
	}
}

void AChillFarmGamePlayerController::UpdateCameraInput()
{
	if (!IsLocalController()) return;
	const auto* FarmerCharacter = GetFarmerCharacter();
	auto* Client = GetWorld()->GetGameViewport();
	const auto bOffscreen = FSlateApplication::IsInitialized() && FSlateApplication::Get().IsRenderingOffScreen();
	const auto bShoulder = FarmerCharacter && FarmerCharacter->UsesShoulderInput();
	// A menu can request a cursor without taking keyboard focus from the viewport.
	if (bAiming && ShouldShowMouseCursor()) bMenuCursor = true;
	if (!bShoulder || !ShouldShowMouseCursor()) bMenuCursor = false;
	const auto bCanLook = Client && !Client->IgnoreInput() && !IsLookInputIgnored() && !IsPaused()
		&& (bOffscreen || CanPositionCursor(GetWorld()));
	SetAiming(bShoulder && bCanLook && !bMenuCursor && !IsWheelOpen());
}

bool AChillFarmGamePlayerController::CanAimAtWorld() const
{
	if (IsWheelOpen()) return false;
	// Losing capture to a menu or another window must not turn a shoulder click into a walk.
	const auto* FarmerCharacter = GetFarmerCharacter();
	return bAiming || !FarmerCharacter || !FarmerCharacter->UsesShoulderInput();
}

void AChillFarmGamePlayerController::SetAiming(bool bInAiming)
{
	if (bAiming == bInAiming) return;
	bAiming = bInAiming;
	bCameraDragging = false;
	if (bAiming)
	{
		// A mouse press that crossed the boundary must never start walking on release.
		bWalkPressed = false;
		ApplyMoveCommand(MoveMachine.OnClickCancelled());
		if (MoveMachine.GetMode() == PlayerMoveRules::EMoveMode::Path)
		{
			ApplyMoveCommand({ true, false });
			MoveMachine.OnPathEnded();
		}
		if (AimDot) AimDot->AddToViewport(1);
	}
	else if (AimDot)
	{
		AimDot->RemoveFromParent();
	}

	SetShowMouseCursor(!bAiming);
	if (!FSlateApplication::IsInitialized() || FSlateApplication::Get().IsRenderingOffScreen()) return;
	if (bAiming)
	{
		if (const auto* Client = GetWorld()->GetGameViewport())
		{
			FarmingCaptureMode = Client->GetMouseCaptureMode();
			FarmingLockMode = Client->GetMouseLockMode();
			bFarmingHidesCursor = Client->HideCursorDuringCapture();
		}
		SetInputMode(FInputModeGameOnly().SetConsumeCaptureMouseDown(false));
	}
	else
	{
		// Leave an input mode installed by another UI alone.
		auto* Client = GetWorld()->GetGameViewport();
		if (!Client || Client->IgnoreInput()) return;
		// IsInPermanentCapture always returns false in PIE, even with a captured game viewport.
		if (Client->GetMouseCaptureMode() != EMouseCaptureMode::CapturePermanently_IncludingInitialMouseDown) return;
		SetInputMode(FInputModeGameAndUI().SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock)
			.SetHideCursorDuringCapture(false));
		// The input mode frees the mouse; the settings themselves go back to what farming had.
		Client->SetMouseCaptureMode(FarmingCaptureMode);
		Client->SetMouseLockMode(FarmingLockMode);
		Client->SetHideCursorDuringCapture(bFarmingHidesCursor);
	}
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

	// Ground streams farther than the navmesh. Ignore a click outside the built tiles or during a rebuild.
	auto* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	FNavLocation Goal;
	if (!GetPawn() || !Navigation || !Navigation->ProjectPointToNavigation(CachedDestination, Goal))
	{
		CheckPathEnded();
		return;
	}

	UAIBlueprintHelperLibrary::SimpleMoveToLocation(this, Goal.Location);
	UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, CursorPointEffect.LoadSynchronous(), CachedDestination,
		FRotator::ZeroRotator, FVector::OneVector, true, true, ENCPoolMethod::None, true);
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

void AChillFarmGamePlayerController::UpdateSprint(float InDeltaSeconds)
{
	if (!Farmer || IsPaused()) return;

	// Standing still with the key held costs nothing.
	const APawn* ControlledPawn = GetPawn();
	const auto bMoving = ControlledPawn && ControlledPawn->GetVelocity().SizeSquared2D() > FMath::Square(10.0);
	Farmer->UpdateSprint(bSprintHeld && bMoving, InDeltaSeconds);
}

void AChillFarmGamePlayerController::OnCameraZoom(const FInputActionValue& InValue)
{
	if (!CanAimAtWorld()) return;
	if (auto* FarmerCharacter = GetFarmerCharacter()) FarmerCharacter->AddCameraZoom(InValue.Get<float>());
}

void AChillFarmGamePlayerController::OnCameraStep(const FInputActionValue& InValue)
{
	const auto Value = InValue.Get<float>();
	if (!CanAimAtWorld() || bAiming || FMath::IsNearlyZero(Value)) return;
	if (auto* FarmerCharacter = GetFarmerCharacter()) FarmerCharacter->StepCameraYaw(Value > 0.f ? 1 : -1);
}

void AChillFarmGamePlayerController::OnCameraDragStarted()
{
	bCameraDragging = !bAiming && CanAimAtWorld();
}

void AChillFarmGamePlayerController::OnCameraDragCompleted()
{
	bCameraDragging = false;
}

void AChillFarmGamePlayerController::OnCameraLook(const FInputActionValue& InValue)
{
	auto* FarmerCharacter = GetFarmerCharacter();
	if (!FarmerCharacter || IsWheelOpen()) return;
	if (bAiming)
	{
		FarmerCharacter->LookOverShoulder(InValue.Get<float>() * FarmerCharacter->GetLookDegreesPerUnit(), 0.f);
	}
	else if (bCameraDragging)
	{
		FarmerCharacter->DragCameraYaw(InValue.Get<float>());
	}
}

void AChillFarmGamePlayerController::OnCameraPitch(const FInputActionValue& InValue)
{
	auto* FarmerCharacter = GetFarmerCharacter();
	if (!bAiming || !FarmerCharacter) return;
	FarmerCharacter->LookOverShoulder(0.f, InValue.Get<float>() * FarmerCharacter->GetLookDegreesPerUnit());
}

AChillFarmGameCharacter* AChillFarmGamePlayerController::GetFarmerCharacter() const
{
	return Cast<AChillFarmGameCharacter>(GetPawn());
}

bool AChillFarmGamePlayerController::ClickAtScreen(const FVector2D& InPixel)
{
	FHitResult Hit;
	if (bAiming || !CanAimAtWorld()) return false;
	if (!GetHitResultAtScreenPosition(InPixel, GetGroundChannel(), true, Hit)) return false;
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

bool AChillFarmGamePlayerController::TraceTarget(ECollisionChannel InChannel, FHitResult& OutHit) const
{
	if (!bAiming) return GetHitResultUnderCursor(InChannel, true, OutHit);
	int32 Width = 0, Height = 0;
	GetViewportSize(Width, Height);
	if (Width <= 0 || Height <= 0) return false;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(ShoulderAim), true, GetPawn());
	return GetHitResultAtScreenPosition(FVector2D(Width * 0.5, Height * 0.5), InChannel, Params, OutHit);
}

bool AChillFarmGamePlayerController::TraceThing(FHitResult& OutHit) const
{
	if (!TraceTarget(ECC_Visibility, OutHit)) return false;
	if (!ClickTrace::IsWild(OutHit.GetComponent())) return true;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(ClickThing), true, bAiming ? GetPawn() : nullptr);
	const FVector Start = OutHit.TraceStart;
	const FVector End = OutHit.TraceEnd;
	return GetWorld() && ClickTrace::Trace(*GetWorld(), Start, End, Params, OutHit);
}

bool AChillFarmGamePlayerController::GetGroundUnderCursor(FVector& OutLocation) const
{
	FHitResult Hit;
	if (!TraceTarget(GetGroundChannel(), Hit)) return false;
	OutLocation = Hit.Location;
	return true;
}

namespace
{
	TAutoConsoleVariable<int32> CVarSeeThrough(
		TEXT("CFG.SeeThrough.Enable"), 1,
		TEXT("1: a clean opening is cut through trees and terrain around the farmer and cursor. 0: off."));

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

	// The opening wraps the farmer from the feet up; the feet also keep the ground under them whole.
	const FVector Focus = ControlledPawn->GetActorLocation();
	float FeetZ = static_cast<float>(Focus.Z);
	if (const auto* PawnCharacter = Cast<ACharacter>(ControlledPawn)) FeetZ -= PawnCharacter->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();

	// Trees open the same way at every zoom. The terrain and cursor openings close on the way down to the shoulder view:
	// there the camera's sweep keeps terrain clear, and a shallow ray to the cursor would bore through every trunk.
	const auto* FarmerCharacter = GetFarmerCharacter();
	const auto Weight = FarmerCharacter ? FarmerCharacter->GetShoulderWeight() : 0.f;
	constexpr float FarmEndShoulderWeight = 0.45f;
	const auto Farm = 1.f - FMath::SmoothStep(0.f, FarmEndShoulderWeight, Weight);
	Instance->SetVectorParameterValue(OcclusionRules::CameraParameter, ToParameter(PlayerCameraManager->GetCameraLocation(), 1.f));
	Instance->SetVectorParameterValue(OcclusionRules::PawnParameter, ToParameter(Focus, SeeThroughTerrainOpening * Farm));

	FVector Cursor;
	const auto CursorOpening = SeeThroughCursorOpening * Farm;
	const auto bCursor = CursorOpening > 0.f && !IsWheelOpen() && GetGroundUnderCursor(Cursor);
	Instance->SetVectorParameterValue(OcclusionRules::CursorParameter,
		bCursor ? ToParameter(Cursor, CursorOpening) : FLinearColor::Transparent);
	Instance->SetVectorParameterValue(OcclusionRules::TreeOpeningParameter, FLinearColor(
		FMath::Lerp(SeeThroughShoulderOpening, SeeThroughFarmerOpening, Farm), bCursor ? CursorOpening : 0.f, 0.f, 0.f));
	Instance->SetVectorParameterValue(OcclusionRules::ShapeParameter,
		FLinearColor(SeeThroughScallop, SeeThroughFrontMargin, FeetZ, 0.f));

	Instance->SetVectorParameterValue(OcclusionRules::LeafShapeParameter,
		FLinearColor(SeeThroughRimLeafLength, SeeThroughRimLeafSpread, SeeThroughRimLeafTone, 1.f));
	Instance->SetVectorParameterValue(OcclusionRules::PadViewParameter, ToParameter(PlayerCameraManager->GetCameraRotation().Vector(), 0.f));
}

void AChillFarmGamePlayerController::OnInputStarted()
{
	FollowTime = 0.f;
	bClickFoundGround = false;
	if (!CanAimAtWorld()) return;
	if (bAiming)
	{
		if (!bUseHeld) OnUseTool();
		return;
	}
	bWalkPressed = true;
	bClickFoundGround = GetGroundUnderCursor(CachedDestination);
	ApplyMoveCommand(MoveMachine.OnClickStarted());
}

// Triggered every frame when the input is held down
void AChillFarmGamePlayerController::OnSetDestinationTriggered()
{
	// The mouse aims the wheel while it is open; it does not walk.
	if (!bWalkPressed || IsWheelOpen()) return;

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
	if (!bWalkPressed) return;
	bWalkPressed = false;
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
	// The mine's floor lies below the map and is none of its tiles.
	if (const auto* Mine = GetWorld()->GetSubsystem<UMineSubsystem>(); Mine && Mine->IsInside()) return nullptr;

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

bool AChillFarmGamePlayerController::IsInReach(const AFarmStation& InStation) const
{
	const auto* TileWorld = GetWorld() ? GetWorld()->GetSubsystem<UTileWorldSubsystem>() : nullptr;
	const APawn* ControlledPawn = GetPawn();
	FIntPoint Standing;
	FIntPoint StationTile;
	if (!TileWorld || !ControlledPawn || !TileWorld->FindTileAt(ControlledPawn->GetActorLocation(), &Standing)) return false;
	if (!TileWorld->FindTileAt(InStation.GetActorLocation(), &StationTile)) return false;
	return InStation.GetTileDistance(StationTile, Standing) <= UseToolRange;
}

void AChillFarmGamePlayerController::OnUseToolPressed()
{
	if (!CanAimAtWorld()) return;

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
	if (!CanAimAtWorld() || !Farmer) return;

	// With the line out the button belongs to the rod, wherever it points.
	if (auto* Rod = UFishingAbility::Find(*Farmer); Rod && Rod->Press(FMath::FRand(), FMath::FRand())) return;

	if (auto* Station = FindStationUnderCursor())
	{
		TapStation(*Station);
		return;
	}

	// Petting works with any tool and takes no energy.
	if (auto* Animal = FindAnimalUnderCursor())
	{
		FIntPoint AnimalTile;
		const auto* TileWorld = GetWorld()->GetSubsystem<UTileWorldSubsystem>();
		const auto bInReach = TileWorld && TileWorld->FindTileAt(Animal->GetActorLocation(), &AnimalTile) && IsInReach(AnimalTile);
		ShowMessage(bInReach ? Animal->Pet() : LOCTEXT("AnimalOutOfReach", "Too far away: walk closer"));
		return;
	}

	if (TapThingUnderCursor()) return;

	FIntPoint Target;
	const auto* Tile = FindTileUnderCursor(Target);
	if (!Tile) return;

	if (!IsInReach(Target))
	{
		UE_LOG(LogCFGPlayerController, Verbose, TEXT("Tile (%d, %d) is out of reach"), Target.X, Target.Y);
		return;
	}

	const auto Slot = Farmer->GetSelectedSlot();
	if (Slot.Tool == EFarmTool::Placeable)
	{
		if (Slot.Item) PlaceFromHand(*Slot.Item, Target);
		return;
	}
	const auto Action = FarmTools::ActionFor(Slot.Tool, *Tile, FarmActions::MakeInput(*Farmer, Target, Slot));
	if (Action == TileFarming::EFarmAction::None) return;
	if (Action == TileFarming::EFarmAction::Fish)
	{
		CastRod(Target);
		return;
	}

	PerformFarmAction(Action, Target, Slot);
}

bool AChillFarmGamePlayerController::PerformFarmAction(TileFarming::EFarmAction InAction, const FIntPoint& InTile, const FFarmToolSlot& InSlot)
{
	const auto* TileWorld = GetWorld() ? GetWorld()->GetSubsystem<UTileWorldSubsystem>() : nullptr;
	if (!Farmer || !TileWorld || !TileWorld->HasTiles() || !IsInReach(InTile)) return false;

	const auto* Tile = TileWorld->GetGrid().FindTile(InTile);
	if (!Tile || !TileFarming::IsActionAllowed(InAction, *Tile, FarmActions::MakeInput(*Farmer, InTile, InSlot))) return false;

	// The ability checks this too; here it is for the message.
	if (const auto Block = Farmer->GetActionBlock(InAction); Block != EFarmActionBlock::None)
	{
		ShowMessage(DescribeBlock(Block));
		return false;
	}

	// In reach, so there is a pawn and it stands on the map.
	FIntPoint Standing;
	TileWorld->FindTileAt(GetPawn()->GetActorLocation(), &Standing);
	const auto Facing = FarmActions::GetFacing(Standing, InTile, GetPawn()->GetActorForwardVector());

	const auto Result = Farmer->DoFarmAction(InAction, InTile, InSlot, Facing);
	if (Result.bDone && InAction == TileFarming::EFarmAction::Refill) ShowMessage(LOCTEXT("CanFilled", "The can is full"));
	if (Result.Crop) ShowMessage(FText::Format(LOCTEXT("Harvested", "+{0} {1}"), FText::AsNumber(Result.Yield),
		ItemRules::GetName(FItemKey::OfCrop(EItemKind::Produce, Result.Crop, Result.Quality))));
	if (Result.bDone && InAction == TileFarming::EFarmAction::Fertilize) ShowMessage(LOCTEXT("Fertilized", "Compost worked into the soil"));
	if (Result.bDone && InAction == TileFarming::EFarmAction::ClearPests) ShowMessage(LOCTEXT("PestsCleared", "The pests are gone"));
	if (Result.Item) ShowMessage(FText::Format(LOCTEXT("Gathered", "+{0} {1}"), FText::AsNumber(Result.Yield), Result.Item->DisplayName));
	if (Result.HitsLeft > 0) ShowMessage(FText::Format(LOCTEXT("HitsLeft", "{0} more {0}|plural(one=hit,other=hits)"), Result.HitsLeft));
	if (Result.bLevelUp) ShowMessage(FText::Format(LOCTEXT("LevelUp", "Level {0}!"), FText::AsNumber(Farmer->GetLevel())));
	return Result.bDone;
}

FText AChillFarmGamePlayerController::DescribeBlock(EFarmActionBlock InBlock)
{
	switch (InBlock)
	{
		case EFarmActionBlock::ToolBroken: return LOCTEXT("ToolBroken", "The hoe is broken: repair it at the workbench");
		case EFarmActionBlock::CanEmpty:   return LOCTEXT("CanEmpty", "The can is empty: fill it at any water");
		case EFarmActionBlock::TooTired:   return LOCTEXT("TooTired", "Too tired. Time to sleep.");
		default:                           return FText::GetEmpty();
	}
}

void AChillFarmGamePlayerController::OnToolWheelOpened()
{
	if (!CanAimAtWorld() || bUseHeld || !Farmer || !IsLocalController()) return;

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
			int32 Now = 0, Max = 0;
			if (Slot.Tool == EFarmTool::Placeable) Entry.Detail = FText::Format(LOCTEXT("PlaceableCount", "x{0}"), FText::AsNumber(Farmer->GetInventory().Count(FItemKey::OfGoods(Slot.Item))));
			if (Farmer->GetToolMeter(Slot.Tool, Now, Max)) Entry.Detail = FText::Format(LOCTEXT("ToolMeter", "{0} / {1}"), FText::AsNumber(Now), FText::AsNumber(Max));
		}
	}
	ToolWheel->SetEntries(Entries, ToolWheelSlots.IndexOfByKey(Farmer->GetSelectedSlot()));
	ToolWheel->SetInfo(LOCTEXT("ToolWheelTitle", "Tools"));
	ToolWheel->AddToViewport(WheelViewportZOrder);

	// The wheel is aimed from the screen centre, so the cursor starts there and comes back afterwards.
	SetAiming(false);
	if (CanPositionCursor(GetWorld()))
	{
		auto MouseX = 0.f;
		auto MouseY = 0.f;
		if (GetMousePosition(MouseX, MouseY)) CursorBeforeWheel = FVector2D(MouseX, MouseY);
		int32 ViewportX = 0, ViewportY = 0;
		GetViewportSize(ViewportX, ViewportY);
		SetMouseLocation(ViewportX / 2, ViewportY / 2);
	}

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
	if (CanPositionCursor(GetWorld()))
	{
		SetMouseLocation(FMath::RoundToInt32(CursorBeforeWheel.X), FMath::RoundToInt32(CursorBeforeWheel.Y));
	}

	if (Farmer && ToolWheelSlots.IsValidIndex(Chosen))
	{
		Farmer->SelectSlot(ToolWheelSlots[Chosen]);
		ShowMessage(FarmTools::GetToolName(Farmer->GetSelectedSlot()));
	}
	ToolWheelSlots.Reset();
}

void AChillFarmGamePlayerController::OpenTileWheel()
{
	if (!bUseHeld || !CanAimAtWorld() || !Farmer || !IsLocalController()) return;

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
	ThingChoices.Reset();
	if (OpenThingWheel()) return;

	const auto* Crops = GetWorld() ? GetWorld()->GetSubsystem<UCropSubsystem>() : nullptr;
	FIntPoint Target;
	const auto* Tile = FindTileUnderCursor(Target);
	if (!Tile || !Crops) return;

	// Every action the tile allows. Planting is asked with "any seed" and then offered once per
	// carried seed that can be planted.
	TArray<const UCropType*> Seeds;
	for (const auto* Crop : Farmer->GetInventory().GetSeedCrops()) if (CropGrowth::IsPlantable(Crop)) Seeds.Add(Crop);
	auto Input = FarmActions::MakeInput(*Farmer, Target, FFarmToolSlot());
	Input.bHasSeed = !Seeds.IsEmpty();

	TileWheelTarget = Target;
	TileWheelChoices.Reset();
	for (const auto Action : TileFarming::GetAllowedActions(*Tile, Input))
	{
		switch (Action)
		{
			case TileFarming::EFarmAction::Harvest:
			case TileFarming::EFarmAction::ClearWeeds:
			case TileFarming::EFarmAction::Pick:
			case TileFarming::EFarmAction::ClearPests:
			case TileFarming::EFarmAction::Fertilize: TileWheelChoices.Add({ Action, FFarmToolSlot::MakeTool(EFarmTool::Hand) }); break;
			case TileFarming::EFarmAction::DigUp:
			case TileFarming::EFarmAction::Till:    TileWheelChoices.Add({ Action, FFarmToolSlot::MakeTool(EFarmTool::Hoe) }); break;
			case TileFarming::EFarmAction::Water:   TileWheelChoices.Add({ Action, FFarmToolSlot::MakeTool(EFarmTool::WateringCan) }); break;
			case TileFarming::EFarmAction::Refill:  TileWheelChoices.Add({ Action, FFarmToolSlot::MakeTool(EFarmTool::WateringCan) }); break;
			case TileFarming::EFarmAction::Chop:    TileWheelChoices.Add({ Action, FFarmToolSlot::MakeTool(EFarmTool::Axe) }); break;
			case TileFarming::EFarmAction::Mine:    TileWheelChoices.Add({ Action, FFarmToolSlot::MakeTool(EFarmTool::Pickaxe) }); break;
			case TileFarming::EFarmAction::Plant:
				for (const UCropType* Seed : Seeds) TileWheelChoices.Add({ Action, FFarmToolSlot::MakeSeeds(Seed) });
				break;
			default: break;
		}
	}

	// Out of reach, too tired or the tool is not ready: the actions are still shown, greyed out, with the reason.
	const auto bInReach = IsInReach(Target);
	TArray<FRadialMenuEntry> Entries;
	for (const auto& Choice : TileWheelChoices)
	{
		auto& Entry = Entries.AddDefaulted_GetRef();
		const auto Block = Farmer->GetActionBlock(Choice.Action);
		Entry.bEnabled = bInReach && Block == EFarmActionBlock::None;
		Entry.Description = !bInReach ? LOCTEXT("OutOfReach", "Out of reach: walk closer")
			: Block != EFarmActionBlock::None ? DescribeBlock(Block)
			: Choice.Action == TileFarming::EFarmAction::Fertilize ? LOCTEXT("FertilizeDesc", "Better soil, and the crop on it grows faster")
			: Choice.Action == TileFarming::EFarmAction::ClearPests ? LOCTEXT("ClearPestsDesc", "They eat at the crop every night and spread to its neighbours")
			: Choice.Action == TileFarming::EFarmAction::ClearWeeds ? LOCTEXT("ClearWeedsDesc", "They take water and food from the crops beside them. Some give compost")
			: Choice.Action == TileFarming::EFarmAction::DigUp ? LOCTEXT("DigUpDesc", "Clears the field for something else. The seed is lost")
			: FarmTools::GetToolDescription(Choice.Slot.Tool);

		const auto Cost = FText::Format(LOCTEXT("EnergyCost", "{0} energy"), FText::AsNumber(FMath::RoundToInt32(Farmer->GetEnergyCost(Choice.Action))));
		switch (Choice.Action)
		{
			case TileFarming::EFarmAction::Harvest: Entry.Label = LOCTEXT("Harvest", "Harvest"); Entry.Detail = Cost; break;
			case TileFarming::EFarmAction::Pick:    Entry.Label = LOCTEXT("Pick", "Pick");       Entry.Detail = Cost; break;
			case TileFarming::EFarmAction::ClearPests: Entry.Label = LOCTEXT("ClearPests", "Pick off pests"); Entry.Detail = Cost; break;
			case TileFarming::EFarmAction::Till:    Entry.Label = LOCTEXT("Till", "Till");       Entry.Detail = Cost; break;
			case TileFarming::EFarmAction::Water:   Entry.Label = LOCTEXT("Water", "Water");     Entry.Detail = Cost; break;
			case TileFarming::EFarmAction::Fertilize: Entry.Label = LOCTEXT("Fertilize", "Spread compost"); Entry.Detail = Cost; break;
			case TileFarming::EFarmAction::ClearWeeds: Entry.Label = LOCTEXT("ClearWeeds", "Pull weeds"); Entry.Detail = Cost; break;
			case TileFarming::EFarmAction::DigUp:   Entry.Label = LOCTEXT("DigUp", "Dig up");    Entry.Detail = Cost; break;
			case TileFarming::EFarmAction::Refill:  Entry.Label = LOCTEXT("Refill", "Fill the can"); break;
			case TileFarming::EFarmAction::Chop:    Entry.Label = LOCTEXT("Chop", "Chop");       Entry.Detail = Cost; break;
			case TileFarming::EFarmAction::Mine:    Entry.Label = LOCTEXT("Mine", "Mine");       Entry.Detail = Cost; break;
			case TileFarming::EFarmAction::Plant:
				Entry.Label = FText::Format(LOCTEXT("PlantSeed", "Plant {0}"), Choice.Slot.Seed->DisplayName);
				Entry.Detail = FText::Format(LOCTEXT("PlantDetail", "x{0}, {1}"),
					FText::AsNumber(Farmer->GetInventory().Count(EItemKind::Seed, Choice.Slot.Seed)), Cost);
				break;
			default: break;
		}
	}

	const auto* ResourceWorld = GetWorld()->GetSubsystem<UResourceSubsystem>();
	auto Info = TileInfo::Describe(*Tile, Crops->FindCrop(Target), ResourceWorld ? ResourceWorld->FindResource(Target) : nullptr,
		Crops->GetGrowthSpeed(Target));
	const auto* Wild = GetWorld()->GetSubsystem<UWildSubsystem>();
	if (const auto Pick = Wild ? Wild->FindPick(Target, Farmer->GetToolLevel(EFarmTool::Hoe)) : FWildPick(); Pick.IsValid())
	{
		Info.Lines.Add(FText::Format(LOCTEXT("ToPick", "{0} x{1} to pick"), Pick.Item->DisplayName, FText::AsNumber(Pick.Count)));
	}
	if (const auto* Fields = GetWorld()->GetSubsystem<UFarmlandRevertSubsystem>())
	{
		if (Input.bHasWeeds)
		{
			Info.Lines.Add(Tile->Type == ETileType::Dirt
				? LOCTEXT("WeedsOnDirt", "Overgrown with weeds: till it to clear them")
				: LOCTEXT("WeedsOnField", "Weeds: pull them by hand or with the hoe"));
		}
		if (Crops->HasCrop(Target) && Fields->CountWeedsBeside(Target) > 0) Info.Lines.Add(LOCTEXT("WeedsBeside", "Weeds beside it take its water and food"));
	}
	TileWheel->SetEntries(Entries);
	TileWheel->SetInfo(Info.Title, Info.Lines);
	ShowTileWheel();
}

void AChillFarmGamePlayerController::ShowTileWheel()
{
	// The target has been picked. Release capture before positioning the wheel at the dot.
	if (bAiming)
	{
		SetAiming(false);
		int32 Width = 0, Height = 0;
		GetViewportSize(Width, Height);
		if (CanPositionCursor(GetWorld())) SetMouseLocation(Width / 2, Height / 2);
	}
	TileWheel->CenterOnCursor();
	TileWheel->AddToViewport(WheelViewportZOrder);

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
	else if (ThingChoices.IsValidIndex(Chosen))
	{
		UseThing(TileWheelTarget, ThingChoices[Chosen]);
	}
	else if (TileWheelChoices.IsValidIndex(Chosen))
	{
		const auto Choice = TileWheelChoices[Chosen];
		PerformFarmAction(Choice.Action, TileWheelTarget, Choice.Slot);
	}
	TileWheelChoices.Reset();
	StationChoices.Reset();
	ThingChoices.Reset();
	WheelStation.Reset();
}

void AChillFarmGamePlayerController::OnWheelAim(const FInputActionValue& InValue)
{
	constexpr double ShoulderLookStickDeadZone = 0.2;
	constexpr float ShoulderLookStickDegreesPerSecond = 140.f;
	const auto Aim = InValue.Get<FVector2D>();
	if (bAiming && Aim.SizeSquared() > FMath::Square(ShoulderLookStickDeadZone))
	{
		const auto Degrees = ShoulderLookStickDegreesPerSecond * GetWorld()->GetDeltaSeconds();
		if (auto* PawnFarmer = GetFarmerCharacter()) PawnFarmer->LookOverShoulder(Aim.X * Degrees, Aim.Y * Degrees);
	}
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
	// Long enough to read: what villagers say is longer than the usual few words.
	constexpr float LeastSeconds = 2.5f;
	constexpr float SecondsPerLetter = 0.07f;
	if (Hud) Hud->ShowMessage(InMessage, FMath::Max(LeastSeconds, InMessage.ToString().Len() * SecondsPerLetter));
}

#undef LOCTEXT_NAMESPACE
