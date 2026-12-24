#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "MenuScene.generated.h"

class UAnimationAsset;
class UCameraComponent;
class USkeletalMesh;
class USkeletalMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;

// One background of the main menu: a camera, a farmer playing a looping animation, and whatever else the
// level designer attaches to this actor (props, lights, a patch of ground).
//
// Place several in the menu map, each with its own spot, camera and animation. When the menu opens, one
// is picked at random (never the one shown last time), shown with everything attached to it, and the
// others are hidden. Attach the scene's props and lights to this actor so they hide and show with it.
UCLASS(BlueprintType)
class CHILLFARMGAME_API AMenuScene : public AActor
{
	GENERATED_BODY()

public:
	AMenuScene();

	// Picks a scene at random, shows it and looks through its camera. Null when the map has no scene.
	static AMenuScene* ShowRandom(const UObject* InWorldContext, APlayerController* InController);

	// Hides every scene of the map.
	static void HideAll(const UObject* InWorldContext);

	// For a scene made while the menu runs: who stands there, what they do, which way they face, and the camera,
	// both against the scene.
	void SetUp(USkeletalMesh* InMesh, UAnimationAsset* InAnimation, double InFarmerYaw, const FTransform& InCamera);

	// Puts a tool into the farmer's hand, against the bone. Null without a mesh.
	UStaticMeshComponent* GiveTool(UStaticMesh* InMesh, FName InBone, const FTransform& InHold);

	// Shows or hides the scene with everything attached to it. A hidden farmer stops animating.
	void SetShown(bool bInShown);

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Menu Scene")
	TObjectPtr<UCameraComponent> Camera;

	// Give it the farmer's skeletal mesh (or a modular farmer's parts following this one).
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Menu Scene")
	TObjectPtr<USkeletalMeshComponent> Farmer;

	// What the farmer does, looped: till, water, plant, harvest, idle.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Menu Scene")
	TObjectPtr<UAnimationAsset> FarmerAnimation;

private:
	// The scene shown the last time the menu opened, so it does not come twice in a row.
	static int32 LastShownIndex;
};
