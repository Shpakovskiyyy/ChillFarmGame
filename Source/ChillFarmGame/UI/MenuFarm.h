#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "MenuFarmRules.h"

#include "MenuFarm.generated.h"

class AFishingFloat;
class AMenuScene;
class ATileVisualGrid;
class UAnimationAsset;
class UFarmSaveGame;
class ULevelStreamingDynamic;
class UProceduralMeshComponent;
class USkeletalMesh;
class UStaticMesh;


// The farm behind the main menu: the land around the last save, drawn by the game's own systems.
//
// The save carries that land (FSavedLand), so no world is generated. The map Continue opens is streamed in
// for its sky, light, fog, toon look and tile grid; its generator is never started. The clock stands still at
// the saved moment, or a little after sunrise for a save from before it, and the menu cannot write a save
// (AMenuGameMode).
UCLASS(NotPlaceable)
class CHILLFARMGAME_API AMenuFarm : public AActor
{
	GENERATED_BODY()

public:
	AMenuFarm();

	// Starts showing the last save. Null when there is none, it carries no land (an older save) or there is no
	// clear view of it; the menu is then untouched.
	static AMenuFarm* Start(UWorld& InWorld, const TSoftObjectPtr<UWorld>& InGameMap);

	virtual void Tick(float DeltaSeconds) override;

	AMenuScene* GetScene() const { return Scene; }

public:
	// The picture is complete (true), or the game's map could not be loaded and the scene is gone (false).
	TDelegate<void(bool)> OnFinished;

private:
	enum class EStep : uint8 { Loading, Appearing, Drawing, Settling, Done };

	void WaitForSunrise() const;
	bool FindView();
	bool SpawnScene();
	void SpawnBuildings() const;
	void SpawnBridges() const;

	// The rod in the farmer's hand and the float on the water.
	void CastLine();

	// Nothing growing may hide the signpost or the farmer.
	void KeepViewFree() const;

	// Land up to the horizon, past the piece the save holds.
	void DrawHorizon();

	// The menu map's own sun and sky, which the game map's replace.
	void RemoveMenuSky() const;
	void Finish(bool bInShown);

	// Takes the farm and its farmer out of the world again.
	void Remove();

protected:
	UPROPERTY(EditAnywhere, Category = "Menu")
	TSoftObjectPtr<USkeletalMesh> FarmerMesh;

	// By EMenuActivity.
	UPROPERTY(EditAnywhere, Category = "Menu")
	TSoftObjectPtr<UAnimationAsset> HarvestAnimation;

	UPROPERTY(EditAnywhere, Category = "Menu")
	TSoftObjectPtr<UAnimationAsset> WaterAnimation;

	UPROPERTY(EditAnywhere, Category = "Menu")
	TSoftObjectPtr<UAnimationAsset> FishAnimation;

	UPROPERTY(EditAnywhere, Category = "Menu")
	TSoftObjectPtr<UAnimationAsset> IdleAnimation;

	UPROPERTY(EditAnywhere, Category = "Menu")
	TSoftObjectPtr<UStaticMesh> RodMesh;

private:
	UPROPERTY(Transient)
	TObjectPtr<const UFarmSaveGame> Save;

	UPROPERTY(Transient)
	TObjectPtr<AMenuScene> Scene;

	UPROPERTY(Transient)
	TObjectPtr<ULevelStreamingDynamic> GameLevel;

	UPROPERTY(Transient)
	TObjectPtr<AFishingFloat> Float;

	UPROPERTY(Transient)
	TObjectPtr<UProceduralMeshComponent> Horizon;

	TWeakObjectPtr<ATileVisualGrid> Visuals;

	FMenuFarmView View;
	FVector Focus = FVector::ZeroVector;
	EStep Step = EStep::Loading;
	double StepStart = 0.0;
	double StartTime = 0.0;
};
