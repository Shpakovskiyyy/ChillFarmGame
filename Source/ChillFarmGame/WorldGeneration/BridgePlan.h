#pragma once

#include "CoreMinimal.h"

class FTileGrid;


// A place where a bridge can stand: straight over the water, two tiles wide, between two flat banks on one level.
struct FBridgeSite
{
	// The bank at the north or west end, of the first of the two lanes. It names the bridge in a save.
	FIntPoint First = FIntPoint::ZeroValue;

	// (1, 0) or (0, 1): from the first bank to the other.
	FIntPoint Along = FIntPoint(1, 0);

	// Water tiles between the banks.
	int32 Length = 1;

	// 0..100, what the repair costs follows from it (BridgeRepair).
	int32 Damage = 0;

	FIntPoint GetSide() const { return FIntPoint(Along.Y, Along.X); }
	FIntPoint GetFarBank() const { return First + Along * (Length + 1); }

	// Both lanes.
	CHILLFARMGAME_API TArray<FIntPoint> GetWaterTiles() const;
	CHILLFARMGAME_API TArray<FIntPoint> GetBankTiles() const;
};


// Where the old bridges of a map are. A pure rule over the map as generated and its seed, like the villages: nothing
// about the places is saved and generation does not know about them, so an older farm gets them too.
namespace BridgePlan
{
	inline constexpr int32 MaxLength = 6;
	inline constexpr int32 MaxBridges = 24;

	// Tiles between two bridges, along the longer axis.
	inline constexpr int32 MinSpacing = 40;

	// A bridge is only worth it where walking around takes more steps than this, or is not possible at all.
	inline constexpr int32 MinDetour = 60;

	inline constexpr int32 MinDamage = 40;

	// The crossing that starts at this bank, if there is one. Its damage is not set.
	CHILLFARMGAME_API TOptional<FBridgeSite> FindCrossing(const FTileGrid& InGrid, const FIntPoint& InFirst, const FIntPoint& InAlong);

	// Whether one can walk from one tile to the other in at most InMaxSteps steps.
	CHILLFARMGAME_API bool CanWalk(const FTileGrid& InGrid, const FIntPoint& InFrom, const FIntPoint& InTo, int32 InMaxSteps);

	// No bank takes a tile of InBlocked.
	CHILLFARMGAME_API TArray<FBridgeSite> Plan(const FTileGrid& InGrid, int32 InSeed, const TSet<FIntPoint>& InBlocked);
}
