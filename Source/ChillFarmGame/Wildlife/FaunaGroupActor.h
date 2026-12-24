#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "FaunaGroupActor.generated.h"

class UMaterialInstanceDynamic;
class UStaticMeshComponent;
class FFaunaGroupSim;
struct FFaunaSpecies;


// The placeholder shapes of one group of wild animals. It decides nothing: UFaunaSubsystem hands it the
// simulation to show. Nothing collides with it, so it never blocks the farmer or takes a tap.
UCLASS(NotPlaceable, Transient)
class CHILLFARMGAME_API AFaunaGroupActor : public AActor
{
	GENERATED_BODY()

public:
	AFaunaGroupActor();

	// Builds the next member's shapes. One at a time, so that no frame has to pay for a whole herd.
	void BuildNext(const FFaunaSpecies& InSpecies, TFunctionRef<UMaterialInstanceDynamic*(const FLinearColor&)> InMaterial);
	int32 NumBodies() const { return Bodies.Num(); }

	// Poses every member where the simulation has it. InGroundZ gives the height under a point.
	void Show(const FFaunaGroupSim& InSim, TFunctionRef<double(const FVector2D&)> InGroundZ, float InDeltaSeconds);

private:
	struct FBody
	{
		// The actor owns the components and keeps them alive.
		USceneComponent* Root = nullptr;
		USceneComponent* Neck = nullptr;
		TArray<USceneComponent*> Legs;
		TArray<USceneComponent*> Wings;
		// Eased towards what the state asks for.
		float Yaw = 0.f;
		float NeckPitch = 0.f;
		float Sink = 0.f;
		float Clock = 0.f;
		double GroundZ = 0.0;
		bool bPlaced = false;
	};

	USceneComponent* AddJoint(USceneComponent* InParent, const FVector& InLocation);
	void AddShape(USceneComponent* InParent, UStaticMesh* InMesh, const FVector& InLocation, const FVector& InSize, float InPitch,
		UMaterialInstanceDynamic* InMaterial);

	TArray<FBody> Bodies;
};
