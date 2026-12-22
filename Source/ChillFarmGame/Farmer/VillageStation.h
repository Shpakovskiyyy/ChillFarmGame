#pragma once

#include "CoreMinimal.h"

#include "FarmStation.h"


// The choices at the village's noticeboard and with its people. FarmStations calls them.
namespace VillageStation
{
	// The orders first, then a donation and, on a festival, its ticket.
	TArray<FStationOption> GetBoardOptions(const FStationContext& InContext);

	// Talking first, so a tap never gives anything away; then a gift of each kind of item carried.
	TArray<FStationOption> GetVillagerOptions(const FStationContext& InContext);

	void DescribeBoard(const FStationContext& InContext, FTileDescription& InOutDescription);
	void DescribeVillager(const FStationContext& InContext, FTileDescription& InOutDescription);

	bool IsVillageVerb(EStationVerb InVerb);
	bool Do(const FStationOption& InOption, const FStationContext& InContext);

	// What to tell the player after Do.
	FText GetMessage(const FStationOption& InOption, const FStationContext& InContext);
}
