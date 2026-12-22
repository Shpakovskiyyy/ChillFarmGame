#pragma once

#include "CoreMinimal.h"

#include "FarmStation.h"


// The henhouse's choices, apart from the other stations because it has many. FarmStations calls them.
namespace HenhouseStation
{
	inline constexpr int32 HousePrice = 400;
	inline constexpr int32 HenPrice = 150;
	inline constexpr int32 FeedPrice = 3;
	inline constexpr int32 FeedPack = 10;
	inline constexpr int32 IncubatorPrice = 300;

	// Before it is built only building it. Afterwards collecting the eggs first, so a tap never spends money.
	TArray<FStationOption> GetOptions(const FStationContext& InContext);

	void Describe(const FStationContext& InContext, FTileDescription& InOutDescription);

	// False for verbs that are not the henhouse's, and when it cannot be done.
	bool Do(const FStationOption& InOption, const FStationContext& InContext);

	// What to tell the player after Do.
	FText GetMessage(const FStationOption& InOption);
}
