#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "FaunaGroupActor.generated.h"

class UStaticMesh;
class UStaticMeshComponent;
class FFaunaGroupSim;
struct FFaunaLook;
struct FFaunaModel;


// The bodies of one group of wild animals. It decides nothing: UFaunaSubsystem hands it the
// simulation to show. Nothing collides with it, so it never blocks the farmer or takes a tap.
UCLASS(NotPlaceable, Transient)
class CHILLFARMGAME_API AFaunaGroupActor : public AActor
{
	GENERATED_BODY()

public:
	AFaunaGroupActor();

	// Builds the next member. One at a time, so that no frame has to pay for a whole herd. The seed gives the
	// group's coats.
	void BuildNext(const FFaunaGroupSim& InSim, uint32 InSeed);
	int32 NumBodies() const { return Bodies.Num(); }

	// Poses every member where the simulation has it. InGroundZ gives the height under a point.
	void Show(const FFaunaGroupSim& InSim, TFunctionRef<double(const FVector2D&)> InGroundZ, float InDeltaSeconds);

private:
	// When a part is to be seen.
	enum class EShown : uint8
	{
		Always,
		OnGround,
		InAir,
	};

	enum class EPose : uint8
	{
		Unset,
		Hidden,
		OnGround,
		InAir,
	};

	struct FPart
	{
		UStaticMeshComponent* Mesh = nullptr;
		EShown Shown = EShown::Always;
	};

	struct FBody
	{
		// From the species table, which lives as long as the game.
		const FFaunaModel* Model = nullptr;
		// The actor owns the components and keeps them alive.
		USceneComponent* Root = nullptr;
		USceneComponent* Neck = nullptr;
		TArray<USceneComponent*> Legs;
		TArray<USceneComponent*> Wings;
		TArray<FPart> Parts;
		EPose Pose = EPose::Unset;
		// Eased towards what the state asks for.
		float Yaw = 0.f;
		float NeckPitch = 0.f;
		float Sink = 0.f;
		float Clock = 0.f;
		double GroundZ = 0.0;
		bool bPlaced = false;
	};

	// The body mesh of a model with its parts at the body's sockets.
	void AddModel(FBody& InOutBody, const FString& InName, TConstArrayView<FName> InParts, EShown InShown, const FFaunaLook& InLook);
	UStaticMeshComponent* AddMesh(FBody& InOutBody, UStaticMesh* InMesh, const FVector& InLocation, EShown InShown, const FFaunaLook& InLook);
	static void SetPose(FBody& InOutBody, EPose InPose);

	TArray<FBody> Bodies;
};
