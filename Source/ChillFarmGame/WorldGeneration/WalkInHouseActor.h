#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WalkInHouse.h"
#include "WalkInHouseActor.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class UStaticMeshComponent;

// The test house in the world (CFG.Show.House): boxes that block, and that fade out of the way while the farmer is
// inside. A lamp lights the room from dusk to morning.
UCLASS(NotBlueprintable, Transient)
class AWalkInHouse : public AActor
{
	GENERATED_BODY()

public:
	AWalkInHouse();

	virtual void Tick(float InDeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type InReason) override;

	// Once, with the actor standing on the middle of the house's ground. No flowers grow there until it goes.
	void Build(int32 InTiles, double InTileSize);

	// Where the farmer's feet go: the middle of the room, or before the door.
	FVector GetRoomSpot() const;
	FVector GetDoorSpot() const;

	bool IsFarmerInside(const FVector& InFarmer) const;

private:
	struct FBuiltPart
	{
		TWeakObjectPtr<UStaticMeshComponent> Mesh;
		TWeakObjectPtr<UMaterialInstanceDynamic> Material; // The mesh keeps it.
		WalkInHouse::FHousePart Shape;
		float Shown = 1.f; // 0: out of the way.
	};

	void ShowPart(FBuiltPart& InOutPart, float InShown) const;

	void ShowLamp();
	void SetGroundTaken(bool bInTaken);

	TArray<FBuiltPart> Parts;
	TArray<FIntPoint> Ground;

	UPROPERTY()
	TObjectPtr<UPointLightComponent> Light;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> LampGlass;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> GlassByDay;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> GlassByNight;

	float LampBrightness = -1.f; // Not shown yet.
	double HalfWidth = 0.0;
	bool bInside = false;
};
