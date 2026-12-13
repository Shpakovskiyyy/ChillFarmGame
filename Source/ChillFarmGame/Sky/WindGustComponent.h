#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WindGustRules.h"
#include "WindGustComponent.generated.h"

class UMaterialInterface;
class UProceduralMeshComponent;


// Painted wind lines that draw themselves in the air around the farmer, hold and fade, faster, heavier
// and more often the harder the wind blows (UWindSubsystem). The rules are WindGustRules, the shapes
// WindGustShapes, the brush M_WindGust (made by -run=WindGustSetup).
//
// Each line is a flat ribbon built once where it appears. Per frame only its custom primitive data
// changes: 0 head (cm), 1 fade, 2 opacity, 3 roughness, 4 split, 5 length (cm), 6 noise phase.
//
// Only in play. CFG.WindGusts.Enable switches them off, CFG.WindGusts.ForceWind previews a wind speed.
// Nothing is saved: they are only for the eye.
UCLASS()
class CHILLFARMGAME_API UWindGustComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWindGustComponent();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

public:
	// Height of the lines above the highest ground under them (at least the farmer's), in cm: over the
	// tallest crowns. Lower when the camera is zoomed in close.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gusts", meta = (Units = "cm"))
	float Height = 650.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gusts")
	TSoftObjectPtr<UMaterialInterface> Material;

private:
	// What one spawn sees of the world.
	struct FView
	{
		FVector Camera = FVector::ZeroVector;
		FVector Farmer = FVector::ZeroVector;
		FVector2D Forward = FVector2D::ZeroVector;
		FVector2D Right = FVector2D::ZeroVector;
		double HalfWidth = 0.0;
	};

	struct FLiveGust
	{
		FWindGust State;
		TArray<int32> Meshes;
		FBox2D Area = FBox2D(ForceInit);
	};

	bool GetView(FView& OutView) const;
	void AdvanceLive(float InWind, float InDeltaSeconds);
	void TrySpawn(float InWind, const FVector2D& InDirection, const FView& InView);
	double GetGroundHeight(const FVector2D& InLocation, const FView& InView) const;
	int32 TakeMesh();
	void Remove(int32 InIndex);
	void Clear();

	UPROPERTY(Transient)
	TArray<TObjectPtr<UProceduralMeshComponent>> Meshes;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> LoadedMaterial;

	TArray<int32> FreeMeshes;
	TArray<FLiveGust> Live;
	FWindGustBag Bags[3];
	FWindGustTuning Tuning;
	FRandomStream Stream;
	float SpawnSeconds = 0.f;
};
