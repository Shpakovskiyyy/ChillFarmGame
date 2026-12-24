#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MenuPlankRules.h"

#include "MenuSign.generated.h"

class UBoxComponent;
class USoundBase;
class USplineMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UTextRenderComponent;

// The signpost of the main menu: a post, a beam and four planks hanging as a ladder, one per menu entry.
// The planks react to the cursor of the owning player controller and a click runs the entry.
//
// The parts are the meshes of /Game/ChillFarmGame/UI/MenuSign (AssetTools/menu_sign builds them); a missing one
// is replaced by an engine basic shape. The actor's +X axis points away from the camera, +Y to the right on
// screen. How the planks move, look and sound is in MenuPlankRules.
UCLASS(BlueprintType)
class CHILLFARMGAME_API AMenuSign : public AActor
{
	GENERATED_BODY()

public:
	AMenuSign();

	virtual void Tick(float DeltaSeconds) override;

	// From the lowest plank to just below the top of the beam, at scale 1. What the menu frames on screen; the
	// post and the top of the beam reach past it.
	static float GetHeight();

	// The middle of that span above the actor's origin.
	static float GetMiddleHeight();

protected:
	// What the cursor and its button did this frame.
	struct FCursor
	{
		// The plank under it, or INDEX_NONE.
		int32 Hovered = INDEX_NONE;

		bool bPressedNow = false;

		bool bHeld = false;

		bool bReleasedNow = false;
	};

	virtual void BeginPlay() override;

	// Adds a mesh without collision.
	UStaticMeshComponent* AddMesh(FName InName, UStaticMesh* InMesh, USceneComponent* InParent, const FVector& InLocation);

	// Adds a basic shape of the given size in centimetres, without collision.
	UStaticMeshComponent* AddShape(FName InName, UStaticMesh* InMesh, USceneComponent* InParent, const FVector& InLocation,
		const FVector& InSize);

	// Outside shipping builds CFG.MenuSign.Hover and CFG.MenuSign.Hold can stand in for the mouse.
	FCursor ReadCursor(const APlayerController& InController);

	// The plank under the cursor, or INDEX_NONE.
	int32 GetHoveredPlank(const APlayerController& InController) const;

	// Asked once, when the menu opens: Continue looks for the save on disk.
	bool CanEnablePlank(int32 InIndex) const;

	// False for INDEX_NONE.
	bool IsPlankEnabled(int32 InIndex) const;

	void Activate(int32 InIndex);

	// Puts the planks where the poses say and hangs the ropes between them.
	void ApplyPoses(TConstArrayView<MenuPlankRules::FPlankPose> InPoses);

	// Colours a plank, its letters, knots and ropes.
	void ApplyLook(int32 InIndex);

	// Sets the material parameters of the sign's own meshes; does nothing on a basic shape. InUnlit 1 takes no
	// scene light and leaves only the glow.
	void PaintMesh(UPrimitiveComponent& InMesh, const FLinearColor& InTint, float InGrey, float InGlow,
		float InUnlit = 0.f) const;

	void Play(MenuPlankRules::EPlankSound InSound);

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

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Menu Sign|Sound")
	TObjectPtr<USoundBase> CreakSound;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Menu Sign|Sound")
	TObjectPtr<USoundBase> KnockSound;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Menu Sign|Sound")
	TObjectPtr<USoundBase> ThudSound;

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

	// The painted lettering, one per plank. Without its mesh the text component above shows the name.
	UPROPERTY(VisibleAnywhere, Category = "Menu Sign")
	TArray<TObjectPtr<UStaticMeshComponent>> Letters;

	// The turns of rope around the beam, left and right.
	UPROPERTY(VisibleAnywhere, Category = "Menu Sign")
	TArray<TObjectPtr<UStaticMeshComponent>> Loops;

	// The knots where ropes meet the planks, and the plank each one's rope holds up.
	UPROPERTY(VisibleAnywhere, Category = "Menu Sign")
	TArray<TObjectPtr<UStaticMeshComponent>> Knots;

	TArray<int32> KnotPlanks;

	// The ropes, and for each: the plank it holds up, its side (-1 left, 1 right) and how far to the side of
	// its knot it starts. The top plank hangs on doubled ropes.
	UPROPERTY(VisibleAnywhere, Category = "Menu Sign")
	TArray<TObjectPtr<USplineMeshComponent>> Ropes;

	TArray<int32> RopePlanks;

	TArray<float> RopeSides;

	TArray<float> RopeSpreads;

	TArray<MenuPlankRules::FPlankLook> Looks;

	// One per plank: its own swing, what it picks up from the plank above and the state it was in last.
	TArray<MenuPlankRules::FPlankSpring> OwnSprings;

	TArray<MenuPlankRules::FPlankSpring> CarriedSprings;

	TArray<MenuPlankRules::EPlankState> States;

	TArray<bool> EnabledPlanks;

	// The plank the mouse button went down on.
	int32 PressedPlank = INDEX_NONE;

	// Whether the button was held last frame, for the console's stand-in mouse.
	bool bWasHeld = false;

	double LastCreakTime = -1.0;
};
