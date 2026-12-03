#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"

#include "ChillFarmGameCharacter.generated.h"

class UAnimInstance;
class UCameraComponent;
class USkeletalMeshComponent;
class USpringArmComponent;

namespace TileFarming { enum class EFarmAction : uint8; }


// The farmer's animation sets.
UENUM()
enum class EFarmerAnimStyle : uint8
{
	// Bouncy cartoon locomotion with farm action clips (ABP_Farmer_Stylized).
	Stylized,
	// The first set, from the UE mannequin (ABP_Farmer). Plays no farm actions.
	Classic,
};


UCLASS(Blueprintable)
class AChillFarmGameCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	AChillFarmGameCharacter();

	// Opens the backpack flap: 0 = closed, 1 = fully open (e.g. ease it over time when the inventory opens).
	UFUNCTION(BlueprintCallable, Category = Backpack)
	void SetBackpackOpenAmount(float OpenAmount);

	// Switches the animation set; also from the console: CFG.Farmer.AnimStyle stylized|classic.
	void SetAnimStyle(EFarmerAnimStyle InStyle);
	EFarmerAnimStyle GetAnimStyle() const { return AnimStyle; }

	// Plays the animation for a farm action that was just done, when the current set has one.
	void PlayFarmAction(TileFarming::EFarmAction InAction);

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Camera)
	UCameraComponent* CameraComponent;
	
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Camera)
	USpringArmComponent* SpringArm;

	// Worn on the body mesh's BackpackSocket; its own anim (e.g. the flap opening) runs independently.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Appearance)
	USkeletalMeshComponent* BackpackMesh;

	// The animation set the farmer starts with.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Animation)
	EFarmerAnimStyle AnimStyle = EFarmerAnimStyle::Stylized;

	UPROPERTY(EditDefaultsOnly, Category = Animation)
	TSubclassOf<UAnimInstance> StylizedAnimClass;

	UPROPERTY(EditDefaultsOnly, Category = Animation)
	TSubclassOf<UAnimInstance> ClassicAnimClass;

};