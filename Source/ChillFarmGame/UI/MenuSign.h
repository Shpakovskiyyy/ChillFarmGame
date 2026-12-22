#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MenuPlankRules.h"

#include "MenuSign.generated.h"

class UBoxComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UTextRenderComponent;

// The signpost of the main menu: a post, a beam and four planks hanging as a ladder, one per menu entry.
// The planks react to the cursor of the owning player controller and a click runs the entry.
//
// The parts are engine basic shapes until the real meshes exist. The actor's +X axis points away from the
// camera, +Y to the right on screen. How the planks move is in MenuPlankRules.
UCLASS(BlueprintType)
class CHILLFARMGAME_API AMenuSign : public AActor
{
	GENERATED_BODY()

public:
	AMenuSign();

	virtual void Tick(float DeltaSeconds) override;

	// From the lowest plank to the top of the beam, at scale 1.
	static float GetHeight();

	// The middle of that span above the actor's origin.
	static float GetMiddleHeight();

protected:
	virtual void BeginPlay() override;

	// Adds a basic shape of the given size in centimetres, without collision.
	UStaticMeshComponent* AddShape(FName InName, UStaticMesh* InMesh, USceneComponent* InParent, const FVector& InLocation,
		const FVector& InSize);

	// The plank under the cursor, or INDEX_NONE.
	int32 GetHoveredPlank(const APlayerController& InController) const;

	// Asked once, when the menu opens: Continue looks for the save on disk.
	bool CanEnablePlank(int32 InIndex) const;

	// False for INDEX_NONE.
	bool IsPlankEnabled(int32 InIndex) const;

	void Activate(int32 InIndex);

	// Puts the planks where the poses say and stretches the ropes between them.
	void ApplyPoses(TConstArrayView<MenuPlankRules::FPlankPose> InPoses);

	void SetColor(UStaticMeshComponent& InShape, const FLinearColor& InColor) const;

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Menu Sign|Look")
	FLinearColor PlankColor = FLinearColor(0.36f, 0.2f, 0.09f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Menu Sign|Look")
	FLinearColor DisabledPlankColor = FLinearColor(0.17f, 0.15f, 0.13f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Menu Sign|Look")
	FLinearColor PostColor = FLinearColor(0.16f, 0.09f, 0.04f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Menu Sign|Look")
	FLinearColor RopeColor = FLinearColor(0.5f, 0.4f, 0.22f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Menu Sign|Look")
	FColor LabelColor = FColor(250, 242, 224);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Menu Sign|Look")
	FColor DisabledLabelColor = FColor(130, 125, 115);

private:
	UPROPERTY(VisibleAnywhere, Category = "Menu Sign")
	TObjectPtr<UStaticMeshComponent> Post;

	UPROPERTY(VisibleAnywhere, Category = "Menu Sign")
	TObjectPtr<UStaticMeshComponent> Beam;

	// One per plank, top to bottom. The pivot is at the plank's top centre and moves with the pose.
	UPROPERTY(VisibleAnywhere, Category = "Menu Sign")
	TArray<TObjectPtr<USceneComponent>> Pivots;

	UPROPERTY(VisibleAnywhere, Category = "Menu Sign")
	TArray<TObjectPtr<UStaticMeshComponent>> Planks;

	UPROPERTY(VisibleAnywhere, Category = "Menu Sign")
	TArray<TObjectPtr<UTextRenderComponent>> Labels;

	// Stay at the rest pose, so a moving plank cannot slip out from under the cursor.
	UPROPERTY(VisibleAnywhere, Category = "Menu Sign")
	TArray<TObjectPtr<UBoxComponent>> HitBoxes;

	// Two per plank, left then right.
	UPROPERTY(VisibleAnywhere, Category = "Menu Sign")
	TArray<TObjectPtr<UStaticMeshComponent>> Ropes;

	// One per plank: its own swing, what it picks up from the plank above and the state it was in last.
	TArray<MenuPlankRules::FPlankSpring> OwnSprings;

	TArray<MenuPlankRules::FPlankSpring> CarriedSprings;

	TArray<MenuPlankRules::EPlankState> States;

	TArray<bool> EnabledPlanks;

	// The plank the mouse button went down on.
	int32 PressedPlank = INDEX_NONE;
};
