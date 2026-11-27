#pragma once

#include "CoreMinimal.h"
#include "Components/PrimitiveComponent.h"

#include "TileDebugRender/TileOverlayData.h"

#include "TileOverlayComponent.generated.h"


// Editor-only primitive that draws the Tile Inspector's overlay: coloured patches over tiles (one
// mesh, vertex colours) and lines. Rebuilt as a whole whenever the overlay changes.
UCLASS()
class UTileOverlayComponent : public UPrimitiveComponent
{
	GENERATED_BODY()

public:
	UTileOverlayComponent();

	void SetOverlay(FTileOverlayData&& InOverlay);

	// UPrimitiveComponent
	virtual FPrimitiveSceneProxy* CreateSceneProxy() override;
	virtual FBoxSphereBounds CalcBounds(const FTransform& LocalToWorld) const override;

private:
	FTileOverlayData Overlay;
};
