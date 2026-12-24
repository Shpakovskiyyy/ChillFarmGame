#pragma once

#include "CoreMinimal.h"

#include "FarmStation.h"


// The sign at an old bridge: repair it with carried wood and stone. FarmStations calls it.
namespace BridgeStation
{
	TArray<FStationOption> GetOptions(const FStationContext& InContext);

	void Describe(const FStationContext& InContext, FTileDescription& InOutDescription);

	// False for verbs that are not the bridge's, and when it cannot be done.
	bool Do(const FStationOption& InOption, const FStationContext& InContext);

	// What to tell the player after Do. Empty for verbs that are not the bridge's.
	FText GetMessage(const FStationOption& InOption);
}
