#pragma once

#include "CoreMinimal.h"
#include "Components/StaticMeshComponent.h"

#include "FarmTool.h"

#include "HeldToolComponent.generated.h"


enum class EFarmerHand : uint8
{
	Right,
	Left,
};


// How one thing sits in the farmer's hand.
struct FHeldItemLook
{
	FName Id;
	EFarmerHand Hand = EFarmerHand::Right;
	// Turn and shift of the mesh in the hand socket (cm).
	FRotator Rotation = FRotator::ZeroRotator;
	FVector Offset = FVector::ZeroVector;
	// Degrees the arm is held away from the body, so a wide thing hangs clear of the clothes and the leg.
	float ArmOut = 0.f;
	// A long tool: the other hand, held near the shaft in an action, closes part of the way.
	bool bTwoHanded = false;
	// A thing that hangs from the fist: the share of its tip away from hanging down that is taken out.
	float Hang = 0.f;
	// Degrees the holding arm is held further out while a two-handed swing is on, or the fingers go into the clothes.
	float SwingOut = 0.f;
	// A thing carried beside the body: how much of the arm's animation gives way to a steady hold, the elbow bent and
	// the hand ahead of the hip, out of the legs' way.
	float Carry = 0.f;
	// Size in the hand, against the mesh.
	float Scale = 1.f;
};


// Pure rules of what is shown in which hand (D88).
namespace HeldItems
{
	// Null for an unknown id. The ids are the tools.json ids of the asset pipeline.
	CHILLFARMGAME_API const FHeldItemLook* Find(FName InId);
	// NAME_None when the tool shows nothing: the hand, and things to place.
	CHILLFARMGAME_API FName IdFor(EFarmTool InTool);
	// The clip that closes this body's hands: A_Farmer_Grip_<model> for a body mesh SK_<model>_Torso. NAME_None for
	// any other mesh, which holds its fingers as animated. Every tool's handle has one radius, so one clip per model
	// is enough; the models' fingers differ too much to share one (AssetTools/tools/tripo_grip_fit.py).
	CHILLFARMGAME_API FName GripAnimFor(const FString& InBodyMeshName);
	// Where the free hand takes the shaft of a two-handed tool: InMain and InFree are the two hands' grips (socket
	// frames, Z along the handle towards the head). The point of the shaft nearest the free hand, kept between a
	// fist's width and a comfortable spread ahead of the leading hand, with the free hand turned the least way that
	// lays its knuckles along the shaft.
	CHILLFARMGAME_API FTransform OffHandGrip(const FTransform& InMain, const FTransform& InFree);
	// How much of that reach to take, 0..1: none when the arm would be stretched straight (InStretch is the distance
	// over the arm's length) or the wrist wrung (InTurn, degrees); fades, so a swing does not snap.
	CHILLFARMGAME_API float ReachWeight(double InStretch, double InTurn);
	// InRotation rolled about the shaft as near to InNeutral as it gets: a fist can close on a shaft from any side,
	// and this is the side that bends the wrist least. The shaft stays where it was in the hand.
	CHILLFARMGAME_API FQuat RollToward(const FQuat& InRotation, const FQuat& InNeutral, const FVector& InShaft);
	// The world rotation of a hanging thing (its mesh's +Y is down) swung towards InDown: all of InShare about the
	// bail it hangs on, half of that about anything else, so the bail stays in the fist.
	CHILLFARMGAME_API FQuat HangRotation(const FQuat& InMesh, const FVector& InBail, const FVector& InDown, float InShare);
}


// The tool in the farmer's hand: the selected one, or the one a farm action is being done with. Attaches its mesh
// to the body mesh's hand socket; the anim instance reads it to close the fingers (D88).
UCLASS()
class CHILLFARMGAME_API UHeldToolComponent : public UStaticMeshComponent
{
	GENERATED_BODY()

public:
	UHeldToolComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// What is in the hand now; null when nothing is.
	const FHeldItemLook* GetShownItem() const { return Shown; }

	// Holds this whatever is selected (NAME_None: nothing), until it is reset: for checks in a running game.
	void ForceItem(TOptional<FName> InId) { Forced = InId; }

	// Takes the hand socket again, after the body mesh changed.
	void Refresh() { Show(Shown ? Shown->Id : NAME_None); }

private:
	FName WantedItem() const;
	void Show(FName InId);
	void Hang();

private:
	UPROPERTY(EditDefaultsOnly, Category = "Held Tool")
	TMap<FName, TSoftObjectPtr<UStaticMesh>> Meshes;

	const FHeldItemLook* Shown = nullptr;
	// How far the hanging thing has swung out for a run, 0..1.
	float Swung = 0.f;
	TOptional<FName> Forced;
};
