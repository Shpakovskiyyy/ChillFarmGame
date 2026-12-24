#pragma once

#include "CoreMinimal.h"

enum class EFarmStationKind : uint8;


// The ground of all the farm's stations together, those that stand and those a save keeps a place for. One lot per kind.
class CHILLFARMGAME_API FStationLots
{
public:
	// Replaces the lot the kind had.
	void Add(EFarmStationKind InKind, const FIntPoint& InCorner);

	// Whether a lot of any other kind covers the tile.
	bool Covers(const FIntPoint& InTile, EFarmStationKind InExcept) const;

	// Whether a lot here keeps off the others: a free tile between two that are bigger than a tile, because a roof
	// reaches over the edge of its lot, and nothing on the tile in front of either.
	bool LeavesRoom(EFarmStationKind InKind, const FIntPoint& InCorner) const;

	const TMap<EFarmStationKind, FIntPoint>& GetCorners() const { return Corners; }

	// The tile south of the middle of the front row, where the farmer walks up to it.
	static FIntPoint GetStepTile(EFarmStationKind InKind, const FIntPoint& InCorner);

private:
	TMap<EFarmStationKind, FIntPoint> Corners;
};
