#pragma once

#include "CoreMinimal.h"

#include "FarmStation.h"


// The barn's choices: cows, sheep, their milk and wool. FarmStations calls them. The feed is the henhouse's too, so
// buying it is HenhouseStation's.
namespace BarnStation
{
	inline constexpr int32 BarnPrice = 1000;
	inline constexpr int32 CowPrice = 800;
	inline constexpr int32 SheepPrice = 500;

	// Before it is built only building it. Afterwards the milk first, so a tap never spends money.
	TArray<FStationOption> GetOptions(const FStationContext& InContext);

	void Describe(const FStationContext& InContext, FTileDescription& InOutDescription);

	// False for verbs that are not the barn's, and when it cannot be done.
	bool Do(const FStationOption& InOption, const FStationContext& InContext);

	// What to tell the player after Do. Empty for verbs that are not the barn's.
	FText GetMessage(const FStationOption& InOption);
}
