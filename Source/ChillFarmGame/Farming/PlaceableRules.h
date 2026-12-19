#pragma once

#include "CoreMinimal.h"

#include "FarmCalendar.h"
#include "WeatherRules.h"

#include "PlaceableRules.generated.h"

class UCropType;
class UPlaceableType;
struct FTileData;


// A thing standing on a tile: what it is and what is in it.
USTRUCT(BlueprintType)
struct FPlacedThing
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Placeable")
	TObjectPtr<const UPlaceableType> Type = nullptr;

	// Honey in a beehive, water in a rain barrel, minutes of fuel in a campfire.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Placeable")
	int32 Amount = 0;

	// What a preserve jar was filled with; none for an empty one.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Placeable")
	TObjectPtr<const UCropType> Crop = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Placeable")
	int32 NightsLeft = 0;
};


// The night a placed thing goes through: of the day that is ending.
struct FPlaceableNight
{
	EFarmSeason Season = EFarmSeason::Spring;
	EWeatherType Weather = EWeatherType::Clear;
	// Growing crops near it, for a beehive.
	int32 Flowers = 0;
};


// Where things can be placed and what they do overnight. Pure: the sums are the rules of each thing
// (RainBarrel, Beehive, PreserveJar, Campfire), this only says which one applies.
namespace PlaceableRules
{
	// Crops this far from a beehive or closer (straight line, in tiles) are its flowers.
	inline constexpr int32 FlowerRadius = 4;

	// Land a resource could stand on, or farmland, with nothing on it. Farmland under a placed thing turns to dirt.
	CHILLFARMGAME_API bool CanPlaceOn(const FTileData& InTile, bool bInHasCrop, bool bInFarmerStandsThere);

	CHILLFARMGAME_API void PassNight(FPlacedThing& InOutThing, const FPlaceableNight& InNight);

	CHILLFARMGAME_API bool IsFlowerOf(const FIntPoint& InCrop, const FIntPoint& InHive);

	// Filled and finished.
	CHILLFARMGAME_API bool IsJarReady(const FPlacedThing& InThing);

	CHILLFARMGAME_API bool IsFireLit(const FPlacedThing& InThing);
}
