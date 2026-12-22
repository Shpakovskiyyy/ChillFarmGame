#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "PlacingGhost.generated.h"

class UMaterialInstanceDynamic;
class UPlaceableSubsystem;
class UPlaceableType;
class UStaticMeshComponent;


// Shows where the thing in the farmer's hand would stand: its shapes in green, or red where it cannot go, and a
// plate on every tile a sprinkler or scarecrow would cover. A placeholder look, without collision.
UCLASS(NotPlaceable, Transient)
class APlacingGhost : public AActor
{
	GENERATED_BODY()

public:
	APlacingGhost();

	// Called every frame while placing; only redraws when something is different.
	void Show(const UPlaceableSubsystem& InPlaceables, const UPlaceableType& InType, const FIntPoint& InTile, bool bInFits);
	void Hide();

private:
	// The next free mesh of the pool.
	UStaticMeshComponent* TakeMesh(const TCHAR* InMesh, const FTransform& InTransform, UMaterialInstanceDynamic* InMaterial);

private:
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Pool;
	int32 Used = 0;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> FitsMaterial = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> BlockedMaterial = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> CoverMaterial = nullptr;

	// What is shown now.
	UPROPERTY(Transient)
	TObjectPtr<const UPlaceableType> ShownType = nullptr;
	FIntPoint ShownTile = FIntPoint::NoneValue;
	uint8 ShownMask = 0;
	bool bShownFits = false;
};
