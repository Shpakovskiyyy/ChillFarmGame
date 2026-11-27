#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "TileDebugRender/TileDebugDrawTile.h"
#include "TileDebugRender/TileOverlayData.h"

#include "TileDebugHighlightSubsystem.generated.h"

class UTileDebugHighlightComponent;
class UTileOverlayComponent;


// Draws over the tile map in an editor world: debug boxes (the inspector's selection) and the
// inspector's overlay (fields and farm sites), each in its own component so they change independently.
UCLASS()
class UTileDebugHighlightSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;

public:
	// Replaces everything that is drawn. An empty array clears the highlight.
	void SetTiles(const TArray<FTileDebugDrawTile>& InTiles);

	// Replaces the overlay. An empty one clears it.
	void SetOverlay(FTileOverlayData&& InOverlay);

private:
	UTileDebugHighlightComponent* GetOrCreateRenderComponent();
	UTileOverlayComponent* GetOrCreateOverlayComponent();

private:
	UPROPERTY(Transient)
	TObjectPtr<UTileDebugHighlightComponent> RenderComponent = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UTileOverlayComponent> OverlayComponent = nullptr;
};
