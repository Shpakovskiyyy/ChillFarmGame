#pragma once

#include "CoreMinimal.h"

#include "FarmStation.h"


// The mine's entrance, its ladder, its rocks and its clay. FarmStations calls it. A hit costs what mining a rock on the
// map costs, and what breaks goes into the backpack as stone or gems.
namespace MineStation
{
	TArray<FStationOption> GetOptions(EFarmStationKind InKind, const FStationContext& InContext);

	void Describe(EFarmStationKind InKind, const FStationContext& InContext, FTileDescription& InOutDescription);

	// False for verbs that are not the mine's, and when it cannot be done.
	bool Do(const FStationOption& InOption, const FStationContext& InContext);

	// What to tell the player after Do. Empty for verbs that are not the mine's.
	FText GetMessage(const FStationOption& InOption, const FStationContext& InContext);
}
