#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "FarmStation.h"

#include "StationPlaces.generated.h"


// Where the small stations of the farm stand, by the north-west tile of their lots. Chosen once and saved with the farm,
// so felling a tree beside one never moves it. The henhouse, barn and mine keep their own place.
UCLASS()
class CHILLFARMGAME_API UStationPlaces : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	const TMap<EFarmStationKind, FIntPoint>& GetAll() const { return Places; }
	// NoneValue when it has none yet.
	FIntPoint Find(EFarmStationKind InKind) const;
	void Set(EFarmStationKind InKind, const FIntPoint& InCorner) { Places.Add(InKind, InCorner); }

	// From a save. Stations that stand already (a load in the middle of play) stay where they are.
	void Restore(const TMap<EFarmStationKind, FIntPoint>& InPlaces);
	void Forget() { Places.Reset(); }

private:
	TMap<EFarmStationKind, FIntPoint> Places;
};
