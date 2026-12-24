#pragma once

#include "CoreMinimal.h"

#include "FarmStation.h"


// The market stall in the village: rent it for a day or a week, and bid at the auction. FarmStations calls it.
namespace MarketStation
{
	TArray<FStationOption> GetOptions(const FStationContext& InContext);

	void Describe(const FStationContext& InContext, FTileDescription& InOutDescription);

	// False for verbs that are not the market's, and when it cannot be done.
	bool Do(const FStationOption& InOption, const FStationContext& InContext);

	// What to tell the player after Do. Empty for verbs that are not the market's.
	FText GetMessage(const FStationOption& InOption, const FStationContext& InContext);
}
