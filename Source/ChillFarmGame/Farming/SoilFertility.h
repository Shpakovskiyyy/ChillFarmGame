#pragma once

#include "CoreMinimal.h"

#include "SoilFertility.generated.h"

// How much a crop asks of the tile it grows on.
UENUM(BlueprintType)
enum class ECropDemand : uint8
{
	Light,     // takes a little: root crops, cover crops that leave the soil as they found it
	Hungry,    // takes a lot: leafy and fruiting crops want fed soil
	Restoring, // gives back: legumes and the like put fertility into the tile
};

// What one growing crop does to a tile's fertility (0..100). Pure rules: they take numbers and
// return a number, nothing touches the world.
//
// The cap is how fertile the tile can get on its own: what the generation gave it, plus what the
// farmer has built up. Draining ignores the cap and stops at 0; raising stops at the cap and never
// lowers a tile that is already above it.
namespace SoilFertility
{
	// The most fertile a tile can be.
	inline constexpr int32 MaxFertility = 100;

	// How far restoring crops bring a tile on their own; compost goes on to MaxFertility.
	inline constexpr int32 RestoredFertility = 80;

	// What compost worked into the soil adds.
	inline constexpr int32 CompostAmount = 10;

	// The fertility change one growth night makes for a crop of this demand.
	CHILLFARMGAME_API int32 GetNightChange(ECropDemand InDemand);

	// The tile's fertility after one night a crop of this demand grew on it. InFertility is clamped
	// to 0..MaxFertility first; raising stops at InCap, draining does not.
	CHILLFARMGAME_API int32 AfterGrowthNight(int32 InFertility, ECropDemand InDemand, int32 InCap);

	// The tile's fertility after a rotten crop was composted into it: CompostAmount more, held at
	// InCap, never lowering a tile already above it.
	CHILLFARMGAME_API int32 AfterCompost(int32 InFertility, int32 InCap);
}
