#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "PlaceableVisuals.generated.h"

class UMaterialInstanceDynamic;
class UPlaceableSubsystem;
class UPlaceableType;
class UPointLightComponent;
class UPrimitiveComponent;
class USceneComponent;


// The components drawn for one placed thing, and what they show, to redraw only what looks different.
USTRUCT()
struct FPlaceablePieces
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<TObjectPtr<USceneComponent>> Components;

	UPROPERTY()
	TObjectPtr<const UPlaceableType> Type = nullptr;

	// A lamp post's light, one of the components.
	UPROPERTY()
	TObjectPtr<UPointLightComponent> Lamp = nullptr;

	// Its lantern, one of the components, and what it wears by day (null for the mesh's own material).
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Lantern = nullptr;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> LanternByDay = nullptr;

	uint8 FenceMask = 0;
	bool bLit = false;
	uint8 TreeStage = 0;
};


// Draws the placed things and is what the cursor and the farmer bump into. One per world, spawned by
// UPlaceableSubsystem. Components, not instances: there are tens to hundreds of them, each with its own collision.
//
// They block Visibility, so they are picked like stations. Those that stop the farmer also cut the navmesh, so
// click paths go around a fence and through its gate.
UCLASS(NotPlaceable, Transient)
class APlaceableVisuals : public AActor
{
	GENERATED_BODY()

public:
	APlaceableVisuals();

	virtual void Tick(float DeltaSeconds) override;

	void Bind(UPlaceableSubsystem& InPlaceables);

	// The tile of the thing a trace hit. False when it hit something else.
	bool FindTileOf(const UPrimitiveComponent* InComponent, FIntPoint& OutTile) const;

	// How bright lamps are in this world now, 0..1.
	static float GetLampBrightness(const UWorld* InWorld);

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void HandleChanged(TConstArrayView<FIntPoint> InTiles);
	void RedrawAll();

	// Draws the thing on the tile, or removes what was drawn there. Does nothing when it looks the same.
	void Redraw(const FIntPoint& InTile);
	void Remove(const FIntPoint& InTile);
	void ShowLamp(const FPlaceablePieces& InPieces, float InBrightness);
	UPointLightComponent* AddLight(const FVector& InLocation, float InIntensity, float InRadius, FPlaceablePieces& InOutPieces);
	UMaterialInstanceDynamic* GetMaterial(const FColor& InColor);
	// Unlit, one per colour. Null without the asset.
	UMaterialInstanceDynamic* GetGlow(const FLinearColor& InColor);

private:
	UPROPERTY(Transient)
	TMap<FIntPoint, FPlaceablePieces> Drawn;

	// One material per colour (FColor::DWColor).
	UPROPERTY(Transient)
	TMap<uint32, TObjectPtr<UMaterialInstanceDynamic>> Materials;

	// What lit lanterns and flames wear, by colour like Materials.
	UPROPERTY(Transient)
	TMap<uint32, TObjectPtr<UMaterialInstanceDynamic>> Glows;

	TMap<TObjectKey<UPrimitiveComponent>, FIntPoint> TileOfComponent;
	TWeakObjectPtr<UPlaceableSubsystem> Placeables;
};
