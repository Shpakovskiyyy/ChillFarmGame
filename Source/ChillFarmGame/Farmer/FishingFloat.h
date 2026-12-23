#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "FishingFloat.generated.h"

class FTileGrid;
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

	// The middle of a water tile, on the surface as it is drawn.
	static FVector GetWaterPlace(const FTileGrid& InGrid, const FIntPoint& InTile);

	// From the rod's tip to a point on the water.
	void Place(const FVector& InRodTip, const FVector& InWater);

	// Keeps the line on the tip of a rod that moves. The tip is in the component's own space.
	void Follow(const USceneComponent& InRod, const FVector& InTip);

	// A fish pulls it under.
	void SetBiting(bool bInBiting) { bBiting = bInBiting; }

private:
	UPROPERTY(VisibleAnywhere, Category = "Fishing")
	TObjectPtr<UStaticMeshComponent> Ball;

	UPROPERTY(VisibleAnywhere, Category = "Fishing")
	TObjectPtr<UStaticMeshComponent> Line;

	void StretchLine(const FVector& InRodTip);

	TWeakObjectPtr<const USceneComponent> Rod;
	FVector Tip = FVector::ZeroVector;

	bool bBiting = false;
	float Seconds = 0.f;
};
