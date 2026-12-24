#include "StationPlaces.h"


FIntPoint UStationPlaces::Find(EFarmStationKind InKind) const
{
	const auto* Place = Places.Find(InKind);
	return Place ? *Place : FIntPoint::NoneValue;
}

void UStationPlaces::Restore(const TMap<EFarmStationKind, FIntPoint>& InPlaces)
{
	for (const auto& Place : InPlaces) if (!Places.Contains(Place.Key)) Places.Add(Place.Key, Place.Value);
}
