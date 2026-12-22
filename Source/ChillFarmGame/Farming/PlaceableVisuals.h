#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "PlaceableVisuals.generated.h"

class UMaterialInstanceDynamic;
class UPlaceableSubsystem;
class UPlaceableType;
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

	void Bind(UPlaceableSubsystem& InPlaceables);

	// The tile of the thing a trace hit. False when it hit something else.
	bool FindTileOf(const UPrimitiveComponent* InComponent, FIntPoint& OutTile) const;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void HandleChanged(TConstArrayView<FIntPoint> InTiles);
	void RedrawAll();

	// Draws the thing on the tile, or removes what was drawn there. Does nothing when it looks the same.
	void Redraw(const FIntPoint& InTile);
	void Remove(const FIntPoint& InTile);
	UMaterialInstanceDynamic* GetMaterial(const FColor& InColor);

private:
	UPROPERTY(Transient)
	TMap<FIntPoint, FPlaceablePieces> Drawn;

	// One material per colour (FColor::DWColor).
	UPROPERTY(Transient)
	TMap<uint32, TObjectPtr<UMaterialInstanceDynamic>> Materials;

	TMap<TObjectKey<UPrimitiveComponent>, FIntPoint> TileOfComponent;
	TWeakObjectPtr<UPlaceableSubsystem> Placeables;
};
