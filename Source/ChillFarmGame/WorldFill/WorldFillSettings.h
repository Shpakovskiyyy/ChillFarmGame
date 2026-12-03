#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "WorldFillSettings.generated.h"

class UDecorationSet;


// How the generated map is filled with resources and decoration (Project Settings > Game > World Fill).
//
// Runtime PCG draws both around the player and the editor camera (see Docs/WorldFilling.md).
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "World Fill"))
class CHILLFARMGAME_API UWorldFillSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

public:
	// Grass, flowers, reeds and the rest of the ground cover. Nothing is scattered without one.
	UPROPERTY(Config, EditAnywhere, Category = "Decoration")
	TSoftObjectPtr<UDecorationSet> DecorationSet;

	// Cells of resources are generated within this distance of the player (or the editor camera) and
	// dropped a little past it. A little beyond the tile chunk streaming radius, so trees stand on
	// ground that is already drawn when they appear on screen.
	UPROPERTY(Config, EditAnywhere, Category = "Resources", meta = (ClampMin = "1000", Units = "cm"))
	float ResourceRadius = 9000.f;

	UPROPERTY(Config, EditAnywhere, Category = "Resources", meta = (ClampMin = "0", Units = "cm"))
	float ResourceCullDistance = 10000.f;

	// Trees and bushes sway in the wind up to this distance from the camera and keep still beyond it
	// (swaying redraws their virtual shadow pages every frame). 0 sways at any distance.
	UPROPERTY(Config, EditAnywhere, Category = "Resources", meta = (ClampMin = "0", Units = "cm"))
	float ResourceSwayDistance = 6000.f;

	UPROPERTY(Config, EditAnywhere, Category = "Decoration", meta = (ClampMin = "1000", Units = "cm"))
	float DecorationRadius = 5000.f;

	UPROPERTY(Config, EditAnywhere, Category = "Decoration", meta = (ClampMin = "0", Units = "cm"))
	float DecorationCullDistance = 4500.f;

	// Like ResourceSwayDistance, for grass and flowers.
	UPROPERTY(Config, EditAnywhere, Category = "Decoration", meta = (ClampMin = "0", Units = "cm"))
	float DecorationSwayDistance = 3500.f;

	// Lets the level viewport generate cells in editor worlds, so the filled map can be looked at
	// without playing.
	UPROPERTY(Config, EditAnywhere, Category = "General")
	bool bPreviewInEditor = true;
};
