#pragma once

#include "CoreMinimal.h"

#include "FarmCalendar.h"
#include "TreeRegrowth.h"

#include "WildRules.generated.h"


// What lies on the ground for a day.
UENUM(BlueprintType)
enum class EForageKind : uint8
{
	Herbs,
	Mushroom,
	// Beside water, all year.
	Clay,
};


// The rules of the wild that are not in a file of their own. How fast things grow back is in TreeRegrowth and
// BerryRegrowth, how much lies around in Forage and Mushrooms.
namespace WildRules
{
	// A tree's size against a grown one (FTileResource::Growth). 0 for a stump: nothing stands there.
	CHILLFARMGAME_API float GetSize(ETreeGrowth InStage);

	// Cutting something this small digs it out: it does not grow back.
	CHILLFARMGAME_API bool IsSapling(float InGrowth);

	// Of InFull hits or goods, what a tree of this size takes or gives. At least 1.
	CHILLFARMGAME_API int32 ScaleBySize(int32 InFull, float InGrowth);

	// One bush in BerryBushOneIn bears berries, decided by its own seed: there are thousands of bushes on a map.
	inline constexpr int32 BerryBushOneIn = 6;
	CHILLFARMGAME_API bool BearsBerries(int32 InResourceSeed);

	// How many berries a bearing bush has. Without a pick it is full. None in winter.
	CHILLFARMGAME_API int32 GetBerries(TOptional<int32> InPickedDay, int32 InToday, EFarmSeason InSeason);

	// Forage is found this far from where the farmer wakes up, in tiles.
	inline constexpr int32 ForageMinDistance = 5;
	inline constexpr int32 ForageMaxDistance = 40;

	// So many places next to a tree get a chance of a mushroom each morning (Mushrooms).
	inline constexpr int32 MushroomSpots = 12;

	// Clay lies in so many places beside water each morning, if there is water near enough (ClayDig).
	inline constexpr int32 ClaySpots = 3;
}
