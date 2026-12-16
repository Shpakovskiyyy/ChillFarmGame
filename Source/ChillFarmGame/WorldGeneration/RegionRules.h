#pragma once

#include "CoreMinimal.h"
#include "RegionData.h"

struct FTileGridLayout;


// The layout, relief and drainage are functions of the seed and settings alone. All distances are
// in tiles (one metre on the game map). No part of the layout goes into the saved tiles.
namespace RegionRules
{
	constexpr uint32 LayoutSalt = 0xD431EAAEu;
	constexpr int32 TreeLine = 29;
	constexpr int32 SnowLine = 48;

	struct FWaterTile
	{
		int32 Index;
		int32 Body;
		uint8 Level;

		bool operator==(const FWaterTile& Other) const = default;
	};

	struct FMap
	{
		FRegionSettings Meadow;
		FRegionSettings Mountains;

		// Complementary weights, so only one float per tile is needed.
		TArray<float> MountainWeight;
		TArray<uint8> Levels;
		TArray<FWaterTile> Water;
		// Directed level constraints. A junction has more than one incoming stream.
		TArray<TPair<int32, int32>> Flow;

		bool IsEnabled() const { return !MountainWeight.IsEmpty(); }
		float MeadowWeight(int32 InIndex) const { return 1.f - MountainWeight[InIndex]; }
	};

	CHILLFARMGAME_API FRegionSettings Meadow();
	CHILLFARMGAME_API FRegionSettings Mountains();

	// Signed distance across a warped cell edge, positive towards the mountains.
	CHILLFARMGAME_API float MountainWeight(float InDistance);

	CHILLFARMGAME_API FMap Generate(const FTileGridLayout& InLayout, FRandomStream Stream,
		const FRegionSettings& InMeadow, const FRegionSettings& InMountains);
}
