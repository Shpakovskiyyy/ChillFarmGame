#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"

#include "FarmStation.h"
#include "FarmTool.h"
#include "TileFarming.h"

#include "ChillFarmGamePlayerController.generated.h"

class UNiagaraSystem;
class UInputMappingContext;
class UInputAction;
class UFarmerComponent;
class UFarmerHudWidget;
class URadialMenuWidget;
struct FInputActionValue;
struct FTileData;
struct FStreamableHandle;

DECLARE_LOG_CATEGORY_EXTERN(LogCFGPlayerController, Log, All);

UCLASS()
class AChillFarmGamePlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	UFarmerComponent* GetFarmer() const { return Farmer; }

	// Does one farming action on a tile within reach, paying its energy: harvests into the inventory,
	// plants a carried seed, tills or waters. False when the tile does not allow it, it is out of
	// reach, or the farmer is too tired. The tool wheel and the tile wheel both end up here.
	bool PerformFarmAction(TileFarming::EFarmAction InAction, const FIntPoint& InTile, const FFarmToolSlot& InSlot);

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

	// Keeps the wheel widgets and the cursor effect loaded once BeginPlay has asked for them.
	TSharedPtr<FStreamableHandle> UiAssetsHandle;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Farming")
	TObjectPtr<UFarmerComponent> Farmer;

protected:
	/** True if the controlled character should navigate to the mouse cursor. */
	uint32 bMoveToMouseCursor : 1;

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void SetupInputComponent() override;

	/** Input handlers for SetDestination action. */
	void OnInputStarted();
	void OnSetDestinationTriggered();
	void OnSetDestinationReleased();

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
	// Does one station choice if the station is in reach, and says what happened.
	bool UseStation(AFarmStation& InStation, const FStationOption& InOption);
	void OpenStationWheel(AFarmStation& InStation);

	void HandleDayStarted(int32 InDay);

	// The tile under the cursor, if there is one.
	const FTileData* FindTileUnderCursor(FIntPoint& OutTile) const;
	bool IsInReach(const FIntPoint& InTile) const;
	TileFarming::FFarmActionInput MakeActionInput(const FIntPoint& InTile, const FFarmToolSlot& InSlot) const;

	void ShowMessage(const FText& InMessage) const;

private:
	// Actions and a mapping context for the inputs that have no asset assigned.
	void CreateFallbackInput();

	void SetWheelSlowMotion(bool bInSlow);
	bool IsWheelOpen() const { return OpenWheel != EOpenWheel::None; }

private:
	FVector CachedDestination;
	float FollowTime; // For how long it has been pressed

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> FallbackMappingContext;

	UPROPERTY(Transient)
	TObjectPtr<URadialMenuWidget> ToolWheel;

	UPROPERTY(Transient)
	TObjectPtr<UFarmerHudWidget> Hud;

	UPROPERTY(Transient)
	TObjectPtr<URadialMenuWidget> TileWheel;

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
	FIntPoint TileWheelTarget = FIntPoint::ZeroValue;

	enum class EOpenWheel : uint8 { None, Tools, Tile };
	EOpenWheel OpenWheel = EOpenWheel::None;

	// The use button is down and has not been handled yet.
	bool bUseHeld = false;
	FTimerHandle TileWheelTimer;
	float TimeDilationBeforeWheel = 1.f;
	FVector2D CursorBeforeWheel = FVector2D::ZeroVector;
};
