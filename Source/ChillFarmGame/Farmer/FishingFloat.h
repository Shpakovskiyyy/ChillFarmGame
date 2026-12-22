#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "FishingFloat.generated.h"

class UStaticMeshComponent;


// The float on the water and the line to it, while the rod is cast. Built from engine shapes until there is art.
UCLASS(NotBlueprintable)
class AFishingFloat : public AActor
{
	GENERATED_BODY()

public:
	AFishingFloat();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	// From the farmer's middle to a point on the water.
	void Place(const FVector& InFrom, const FVector& InWater);

	// A fish pulls it under.
	void SetBiting(bool bInBiting) { bBiting = bInBiting; }

private:
	UPROPERTY(VisibleAnywhere, Category = "Fishing")
	TObjectPtr<UStaticMeshComponent> Ball;

	UPROPERTY(VisibleAnywhere, Category = "Fishing")
	TObjectPtr<UStaticMeshComponent> Line;

	bool bBiting = false;
	float Seconds = 0.f;
};
