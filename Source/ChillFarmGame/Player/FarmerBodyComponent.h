#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"

#include "FarmerLook.h"

#include "FarmerBodyComponent.generated.h"

class USkeletalMeshComponent;
class UStaticMeshComponent;


// Puts a farmer's body together on a character (D88): the character's own mesh wears the torso, which has the
// hand, back and hat sockets and runs the animation; head, legs and feet follow its pose, the hat and extras
// hang from the head.
UCLASS()
class CHILLFARMGAME_API UFarmerBodyComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	// Wears the look as given (FarmerLooks::Resolve is the caller's). False, changing nothing, when its torso
	// is missing.
	bool Wear(const FFarmerLook& InLook);

	// Back to the one-piece farmer the game had before.
	void WearOriginal();

	// Whether the worn torso came with backpack straps: its pack then wants to be the one without its own loops.
	bool HasStraps() const;

private:
	USkeletalMeshComponent* GetBody() const;
	USkeletalMeshComponent* FollowingPart(TObjectPtr<USkeletalMeshComponent>& InOutPart, FName InName);
	UStaticMeshComponent* HangingPart(const FString& InMeshPath, FName InSocket);
	void RemoveHanging();

private:
	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> Head;

	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> Legs;

	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> Feet;

	// Worn with the torso they were fitted to.
	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> Straps;

	// The hat and the extras.
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Hanging;
};
