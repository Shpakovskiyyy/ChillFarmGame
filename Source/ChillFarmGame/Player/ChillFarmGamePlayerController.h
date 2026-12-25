#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "GameFramework/PlayerController.h"

#include "FarmStation.h"
#include "FarmTool.h"
#include "PlacedThings.h"
#include "PlayerMoveRules.h"
#include "TileFarming.h"

#include "ChillFarmGamePlayerController.generated.h"

class AChillFarmGameCharacter;
class AFarmAnimal;
class APlacingGhost;
class UAimDotWidget;
class UMaterialParameterCollection;
class UNiagaraSystem;
class UInputMappingContext;
class UInputAction;
class UFarmerAttributeSet;
class UFarmerComponent;
class UEnhancedInputComponent;
class UFarmerHudWidget;
class UJournalWidget;
class URadialMenuWidget;
struct FFishingNews;
struct FInputActionValue;
struct FTileData;
struct FStreamableHandle;
enum class EFarmActionBlock : uint8;
enum class EJournalPage : uint8;

DECLARE_LOG_CATEGORY_EXTERN(LogCFGPlayerController, Log, All);


UCLASS()
class AChillFarmGamePlayerController : public APlayerController, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	UFarmerComponent* GetFarmer() const { return Farmer; }

	// Energy, effects and farm actions. Here like the farmer, because pawns come and go; the pawn is its avatar.
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;

	// Does one farming action on a tile within reach, paying its energy: harvests into the inventory,
	// plants a carried seed, tills or waters. False when the tile does not allow it, it is out of
	// reach, or the farmer is too tired. The tool wheel and the tile wheel both end up here.
	bool PerformFarmAction(TileFarming::EFarmAction InAction, const FIntPoint& InTile, const FFarmToolSlot& InSlot);

	PlayerMoveRules::EMoveMode GetMoveMode() const { return MoveMachine.GetMode(); }

	// A click at a screen pixel, through the same trace and move machine as the mouse (dev commands
	// in PlayerControlsDebug). False when the Ground channel finds nothing there.
	bool ClickAtScreen(const FVector2D& InPixel);

	// What a tap on the station does: its first choice, when it is in reach. False when that did not happen.
	bool TapStation(AFarmStation& InStation);
	// Does one station choice if the station is in reach, and says what happened.
	bool UseStation(AFarmStation& InStation, const FStationOption& InOption);

	// Pauses the game and opens the journal, or turns an open one to the page. Not while a wheel is open.
	void OpenJournal(EJournalPage InPage);
	void CloseJournal();
	bool IsJournalOpen() const;
	// The journal or a wheel is open.
	bool IsInMenu() const { return IsWheelOpen() || IsJournalOpen(); }

	// A few words at the edge of the screen.
	void ShowMessage(const FText& InMessage) const;

protected:
	AChillFarmGamePlayerController();

	/** Time Threshold to know if it was a short press */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input)
	float ShortPressThreshold = 0.3f;

	/** FX Class that we will spawn when clicking. Soft: loaded in the background at BeginPlay. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input)
	TSoftObjectPtr<UNiagaraSystem> CursorPointEffect;

	/** MappingContext */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category=Input, meta=(AllowPrivateAccess = "true"))
	UInputMappingContext* DefaultMappingContext;

	/** Jump Input Action */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category=Input, meta=(AllowPrivateAccess = "true"))
	UInputAction* SetDestinationClickAction;

	/** Tapped: uses the selected tool on the tile under the cursor (the hand harvests, the hoe tills, the can waters, seeds
	 * are planted). Held for TileWheelHoldSeconds: opens the tile wheel on that tile; released: does the highlighted action. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category=Input, meta=(AllowPrivateAccess = "true"))
	UInputAction* UseToolAction;

	/** Held to open the tool wheel, released to take the highlighted tool. Empty: Tab and the left
	 * shoulder, from a mapping context made at runtime. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category=Input, meta=(AllowPrivateAccess = "true"))
	UInputAction* ToolWheelAction;

	/** Axis2D. Aims the open wheel with a stick. Empty: the right gamepad stick, made at runtime. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category=Input, meta=(AllowPrivateAccess = "true"))
	UInputAction* WheelAimAction;

	/** Axis2D (X right, Y forward). Walks directly, relative to the camera; cancels a click path. Empty: WASD, made at runtime. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category=Input, meta=(AllowPrivateAccess = "true"))
	UInputAction* MoveAction;

	/** Held to sprint while walking, which uses energy. Empty: the left Shift and the left stick's button, made at runtime. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category=Input, meta=(AllowPrivateAccess = "true"))
	UInputAction* SprintAction;

	/** Axis1D, positive zooms in. Empty: the mouse wheel, made at runtime. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category=Input, meta=(AllowPrivateAccess = "true"))
	UInputAction* CameraZoomAction;

	/** Axis1D, one camera step per press, the sign says which way. Empty: E (+) and Q (-), made at runtime. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category=Input, meta=(AllowPrivateAccess = "true"))
	UInputAction* CameraStepAction;

	/** Held to turn the camera with the mouse. Empty: the middle mouse button, made at runtime. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category=Input, meta=(AllowPrivateAccess = "true"))
	UInputAction* CameraDragAction;

	/** Axis1D, sideways movement for middle drag and shoulder look. Empty: Mouse X, made at runtime. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category=Input, meta=(AllowPrivateAccess = "true"))
	UInputAction* CameraLookAction;

	/** Axis1D, vertical movement for shoulder look. Empty: Mouse Y, made at runtime. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category=Input, meta=(AllowPrivateAccess = "true"))
	UInputAction* CameraPitchAction;

	/** Radius (cm) of the opening cut around the farmer through trees (D39); small trees get a smaller one. 0 turns it off. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "See Through", meta = (ClampMin = "0"))
	float SeeThroughFarmerOpening = 130.f;

	/** Radius (cm) of the opening around the farmer through banks and cliffs, which hide less than crowns. 0 turns it off. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "See Through", meta = (ClampMin = "0"))
	float SeeThroughTerrainOpening = 80.f;

	/** Radius (cm) of the opening around the ground point under the cursor. 0 turns it off. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "See Through", meta = (ClampMin = "0"))
	float SeeThroughCursorOpening = 80.f;

	/** Radius (cm) of the opening through trees in the shoulder view, where the farmer fills more of the screen. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "See Through", meta = (ClampMin = "0"))
	float SeeThroughShoulderOpening = 90.f;

	/** How deep the scallops of the opening's outline are, as a share of its radius. 0: a smooth outline. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "See Through", meta = (ClampMin = "0", ClampMax = "0.5"))
	float SeeThroughScallop = 0.12f;

	/** Length (cm) of the leaves that rim the opening in tree crowns. 0 turns them off. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "See Through|Leaf Rim", meta = (ClampMin = "0"))
	float SeeThroughRimLeafLength = 46.f;

	/** How unevenly the leaves let go as the opening nears, as a share of their length. 0: an even ring. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "See Through|Leaf Rim", meta = (ClampMin = "0", ClampMax = "1"))
	float SeeThroughRimLeafSpread = 0.35f;

	/** How much lighter and darker than the crown the leaves are. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "See Through|Leaf Rim", meta = (ClampMin = "0", ClampMax = "1"))
	float SeeThroughRimLeafTone = 0.5f;

	/** The cut stops this far (cm) in front of the farmer or the cursor's point, except in trees rooted in front of them. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "See Through", meta = (ClampMin = "0"))
	float SeeThroughFrontMargin = 40.f;

	/** How far from the character's tile the tool reaches, in tiles (diagonals count as one). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Farming", meta = (ClampMin = "0"))
	int32 UseToolRange = 2;

	/** How long the use button is held before the tile wheel opens instead of using the tool. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "UI", meta = (ClampMin = "0.05"))
	float TileWheelHoldSeconds = 0.25f;

	/** Game speed while a wheel is open, like a weapon wheel's slow motion. 1 keeps time running. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "UI", meta = (ClampMin = "0.01", ClampMax = "1"))
	float WheelTimeDilation = 0.2f;

	// Widget classes are soft, so a widget Blueprint set here (and its textures and fonts) loads with
	// the controller's BeginPlay, not with every asset that references the controller. Empty: the
	// C++ widget. The wheels load in the background at BeginPlay, before they are first opened.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "UI")
	TSoftClassPtr<URadialMenuWidget> ToolWheelClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "UI")
	TSoftClassPtr<URadialMenuWidget> TileWheelClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "UI")
	TSoftClassPtr<UFarmerHudWidget> HudClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "UI")
	TSoftClassPtr<UAimDotWidget> AimDotClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "UI")
	TSoftClassPtr<UJournalWidget> JournalClass;

	// Keeps the wheel widgets and the cursor effect loaded once BeginPlay has asked for them.
	TSharedPtr<FStreamableHandle> UiAssetsHandle;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Farming")
	TObjectPtr<UFarmerComponent> Farmer;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Farming")
	TObjectPtr<UAbilitySystemComponent> AbilitySystem;

	// The ability system finds it here by itself: it looks for sets that belong to its actor.
	UPROPERTY()
	TObjectPtr<UFarmerAttributeSet> FarmerAttributes;

protected:
	virtual void BeginPlay() override;
	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void SetupInputComponent() override;
	virtual void PlayerTick(float DeltaTime) override;
	virtual void UpdateCameraManager(float DeltaSeconds) override;
	virtual void UpdateHiddenComponents(const FVector& ViewLocation,
		TSet<FPrimitiveComponentId>& HiddenComponents) override;

	/** Input handlers for SetDestination action. */
	void OnInputStarted();
	void OnSetDestinationTriggered();
	void OnSetDestinationReleased();

	/** Movement keys and camera input. */
	void OnMove(const FInputActionValue& InValue);
	void OnMoveCompleted();
	void OnSprintStarted() { bSprintHeld = true; }
	void OnSprintCompleted() { bSprintHeld = false; }
	void UpdateSprint(float InDeltaSeconds);
	void OnCameraZoom(const FInputActionValue& InValue);
	void OnCameraStep(const FInputActionValue& InValue);
	void OnCameraDragStarted();
	void OnCameraDragCompleted();
	void OnCameraLook(const FInputActionValue& InValue);
	void OnCameraPitch(const FInputActionValue& InValue);

	// Carries out what the move machine decided.
	void ApplyMoveCommand(const PlayerMoveRules::FMoveCommand& InCommand);
	// Ends Path mode once the path follower is idle again (arrived, failed or aborted).
	void CheckPathEnded();

	// Both station and terrain picking follow the dot while aiming, the cursor otherwise.
	bool TraceTarget(ECollisionChannel InChannel, FHitResult& OutHit) const;
	// The station, animal or placed thing under the cursor or dot, through trees and rocks (ClickTrace).
	bool TraceThing(FHitResult& OutHit) const;
	// The ground under the cursor or dot, through trees and rocks (CFGCollision::Ground).
	bool GetGroundUnderCursor(FVector& OutLocation) const;
	// CFGCollision::Ground on a tile world; Visibility on a map without one.
	ECollisionChannel GetGroundChannel() const;

	// Writes the camera, the farmer and the cursor into MPC_World for the see-through materials.
	void UpdateSeeThrough();

	AChillFarmGameCharacter* GetFarmerCharacter() const;

	/** Input handlers for UseTool: a tap uses the selected tool, a hold opens the tile wheel. */
	void OnUseToolPressed();
	void OnUseToolReleased();
	void OnUseTool();

	void OpenTileWheel();
	void CloseTileWheel();

	void OnToolWheelOpened();
	void OnToolWheelClosed();
	void OnWheelAim(const FInputActionValue& InValue);

	// A station under the cursor, if there is one.
	AFarmStation* FindStationUnderCursor() const;
	// A hen or the dog under the cursor, if there is one.
	AFarmAnimal* FindAnimalUnderCursor() const;
	// Casts the rod onto a water tile in reach, or says why not.
	void CastRod(const FIntPoint& InTile);
	void HandleFishingNews(const FFishingNews& InNews);
	void OpenStationWheel(AFarmStation& InStation);

	// Placed things and worn paths (ChillFarmGamePlayerControllerPlacing.cpp).
	bool FindThingUnderCursor(FIntPoint& OutTile) const;
	bool FindStandingTile(FIntPoint& OutTile) const;
	// Does what a tap does on the thing under the cursor. False when there is none, or it has nothing for a tap.
	bool TapThingUnderCursor();
	// Does one choice at a thing if it is in reach, and says what happened.
	bool UseThing(const FIntPoint& InTile, const FThingOption& InOption);
	// False when there is no thing under the cursor.
	bool OpenThingWheel();
	void PlaceFromHand(const UPlaceableType& InType, const FIntPoint& InTile);
	void UpdatePlacingGhost();
	void UpdatePathSteps();

	void HandleDayStarted(int32 InDay);

	// The journal (ChillFarmGamePlayerControllerJournal.cpp).
	void OnJournalToggled();
	void OnJournalPage(const FInputActionValue& InValue);
	void OnJournalClick();
	void OnJournalScroll(const FInputActionValue& InValue);
	void OnJournalMoveAcross(const FInputActionValue& InValue);
	void OnJournalMoveDown(const FInputActionValue& InValue);

	// The tile under the cursor, if there is one.
	const FTileData* FindTileUnderCursor(FIntPoint& OutTile) const;
	bool IsInReach(const FIntPoint& InTile) const;
	// Counted from the nearest side of the station.
	bool IsInReach(const AFarmStation& InStation) const;

	// What to tell the player about an action the farmer cannot do now.
	static FText DescribeBlock(EFarmActionBlock InBlock);

private:
	// Actions and a mapping context for the inputs that have no asset assigned.
	void CreateFallbackInput();
	void CreateJournalInput(UInputMappingContext& InContext);
	void BindJournalInput(UEnhancedInputComponent& InInput);

	void UpdateCameraInput();
	bool CanAimAtWorld() const;
	void SetAiming(bool bInAiming);
	void ShowTileWheel();

	void SetWheelSlowMotion(bool bInSlow);
	bool IsWheelOpen() const { return OpenWheel != EOpenWheel::None; }

private:
	static inline constexpr int32 WheelViewportZOrder = 10;
	static inline constexpr int32 JournalViewportZOrder = 20;

	FVector CachedDestination;
	float FollowTime; // For how long it has been pressed

	// Click paths, held-click follows and the movement keys, and which of them is in charge.
	PlayerMoveRules::FMoveMachine MoveMachine;
	FVector2D MoveKeys = FVector2D::ZeroVector;
	bool bSprintHeld = false;
	bool bCameraDragging = false;
	bool bAiming = false;
	bool bMenuCursor = false;
	bool bWalkPressed = false;
	// The viewport's mouse settings from before aiming, put back afterwards.
	EMouseCaptureMode FarmingCaptureMode = EMouseCaptureMode::NoCapture;
	EMouseLockMode FarmingLockMode = EMouseLockMode::DoNotLock;
	bool bFarmingHidesCursor = true;
	// The click being held has hit the ground at least once, so CachedDestination is its own.
	bool bClickFoundGround = false;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialParameterCollection> WorldCollection;

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> FallbackMappingContext;

	UPROPERTY(Transient)
	TObjectPtr<URadialMenuWidget> ToolWheel;

	UPROPERTY(Transient)
	TObjectPtr<UFarmerHudWidget> Hud;

	UPROPERTY(Transient)
	TObjectPtr<UAimDotWidget> AimDot;

	UPROPERTY(Transient)
	TObjectPtr<URadialMenuWidget> TileWheel;

	UPROPERTY(Transient)
	TObjectPtr<UJournalWidget> Journal;

	// Made at runtime: they have to work in the pause.
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> JournalToggleAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> JournalCloseAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> JournalPageAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> JournalClickAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> JournalScrollAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> JournalMoveAcrossAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> JournalMoveDownAction;

	UPROPERTY(Transient)
	TObjectPtr<APlacingGhost> PlacingGhost;

	// Where the farmer's last step was. Unset before the first.
	TOptional<FIntPoint> LastSteppedTile;

	// The slots the open tool wheel shows, in slice order.
	TArray<FFarmToolSlot> ToolWheelSlots;

	// One slice of the tile wheel: an action and the tool or seed it is done with.
	struct FTileWheelChoice
	{
		TileFarming::EFarmAction Action = TileFarming::EFarmAction::None;
		FFarmToolSlot Slot;
	};
	TArray<FTileWheelChoice> TileWheelChoices;

	// Set while the tile wheel shows a station's choices instead of a tile's.
	TWeakObjectPtr<AFarmStation> WheelStation;
	TArray<FStationOption> StationChoices;
	// Filled while it shows a placed thing's, on TileWheelTarget.
	TArray<FThingOption> ThingChoices;
	FIntPoint TileWheelTarget = FIntPoint::ZeroValue;

	enum class EOpenWheel : uint8 { None, Tools, Tile };
	EOpenWheel OpenWheel = EOpenWheel::None;

	// The use button is down and has not been handled yet.
	bool bUseHeld = false;
	FTimerHandle TileWheelTimer;
	float TimeDilationBeforeWheel = 1.f;
	FVector2D CursorBeforeWheel = FVector2D::ZeroVector;
};
