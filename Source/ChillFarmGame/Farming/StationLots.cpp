#include "StationLots.h"
#include "FarmStation.h"
#include "StationLot.h"


namespace StationLotsPrivate
{
	bool IsBig(const FIntPoint& InSize) { return InSize.X * InSize.Y > 1; }

	// Tiles from one lot to the other, diagonals counted as one. 0 when they overlap, 1 when they touch.
	int32 GetDistanceBetween(const FIntPoint& InCorner, const FIntPoint& InSize, const FIntPoint& InOther, const FIntPoint& InOtherSize)
	{
		const auto X = FMath::Max3(InOther.X - (InCorner.X + InSize.X - 1), InCorner.X - (InOther.X + InOtherSize.X - 1), 0);
		const auto Y = FMath::Max3(InOther.Y - (InCorner.Y + InSize.Y - 1), InCorner.Y - (InOther.Y + InOtherSize.Y - 1), 0);
		return FMath::Max(X, Y);
	}
}

void FStationLots::Add(EFarmStationKind InKind, const FIntPoint& InCorner)
{
	Corners.Add(InKind, InCorner);
}

bool FStationLots::Covers(const FIntPoint& InTile, EFarmStationKind InExcept) const
{
	for (const auto& Lot : Corners)
	{
		if (Lot.Key != InExcept && StationLot::GetDistance(Lot.Value, FarmStations::GetLotSize(Lot.Key), InTile) == 0) return true;
	}
	return false;
}

bool FStationLots::LeavesRoom(EFarmStationKind InKind, const FIntPoint& InCorner) const
{
	using namespace StationLotsPrivate;

	const auto Size = FarmStations::GetLotSize(InKind);
	if (Covers(GetStepTile(InKind, InCorner), InKind)) return false;

	for (const auto& Lot : Corners)
	{
		if (Lot.Key == InKind) continue;

		const auto OtherSize = FarmStations::GetLotSize(Lot.Key);
		const int32 Closest = IsBig(Size) && IsBig(OtherSize) ? 2 : 1;
		if (GetDistanceBetween(InCorner, Size, Lot.Value, OtherSize) < Closest) return false;
		if (StationLot::GetDistance(InCorner, Size, GetStepTile(Lot.Key, Lot.Value)) == 0) return false;
	}
	return true;
}

FIntPoint FStationLots::GetStepTile(EFarmStationKind InKind, const FIntPoint& InCorner)
{
	return InCorner + StationLot::GetFrontOffset(FarmStations::GetLotSize(InKind)) + FIntPoint(0, 1);
}
