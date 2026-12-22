#pragma once

#include "CoreMinimal.h"

#include "HarvestQuality.h"
#include "TileInfo.h"

class UCropType;
class UItemType;
class UFarmerComponent;
class UPlaceableSubsystem;
class UPlaceableType;
struct FPlacedThing;


// What one choice at a placed thing does.
enum class EThingVerb : uint8
{
	// Rain barrel into the watering can.
	TakeWater,
	TakeHoney,
	TakePreserves,
	// One of a crop into an empty jar.
	FillJar,
	AddWood,
	// As much wood as fits and is carried.
	FillFire,
	// Eats cooked produce at a burning fire.
	Cook,
	TakeCompost,
	// Every rotten crop that is carried and fits, or enough of a fresh one for one compost.
	AddRotten,
	AddFresh,
	// One harvested crop into its seeds.
	MakeSeeds,
	// Sap, crabs or fruit.
	TakeGoods,
	// Berries into a crab pot, as many as fit and are carried.
	AddBait,
	// As much as the mill, the oven or the press can make out of what is carried.
	MakeGoods,
	// One kind of goods into an empty workshop, as many as fit and are carried.
	LoadGoods,
	// Whatever a workshop has made by now, or what went in when it is too early.
	EmptyWorkshop,
	// Takes the thing back into the backpack. Never done by a tap.
	PickUp,
};


// One choice at a placed thing, ready to be shown on the wheel and done.
struct FThingOption
{
	EThingVerb Verb = EThingVerb::PickUp;
	const UCropType* Crop = nullptr;
	const UItemType* Item = nullptr;
	EHarvestQuality Quality = EHarvestQuality::Normal;

	FText Label;
	FText Detail;
	// What it does, or why it cannot be done now.
	FText Description;
	bool bEnabled = true;
	// Off for what should be chosen on purpose, on the wheel.
	bool bOnTap = true;
};


// What the farmer does with placed things, like FarmStations for the stations: apart from the controller, so it
// is tested without one. Reach is the controller's.
namespace PlacedThings
{
	// The wheel's choices. Picking up is always the last one.
	CHILLFARMGAME_API TArray<FThingOption> GetOptions(const FPlacedThing& InThing, const UFarmerComponent& InFarmer);

	// What a tap does: the first choice that can be done. Without one, the first that cannot, to say why. A jar
	// is filled by a tap only when there is one crop to choose, like a seed maker or a workshop. A tap never composts
	// fresh crops and never empties a workshop before its goods are at their best. nullptr when the thing has nothing
	// for a tap.
	CHILLFARMGAME_API const FThingOption* FindTapOption(TConstArrayView<FThingOption> InOptions);

	// The info panel above the wheel.
	CHILLFARMGAME_API FTileDescription Describe(const FPlacedThing& InThing);

	// Does the choice and says what happened. False when it cannot be done any more.
	CHILLFARMGAME_API bool Do(const FThingOption& InOption, const FIntPoint& InTile, UPlaceableSubsystem& InPlaceables, UFarmerComponent& InFarmer,
		FText& OutMessage);

	// Puts one of a carried thing on the tile. False when it does not fit there or there is none.
	CHILLFARMGAME_API bool Place(const UPlaceableType& InType, const FIntPoint& InTile, const FIntPoint& InFarmerTile,
		UPlaceableSubsystem& InPlaceables, UFarmerComponent& InFarmer);
}
