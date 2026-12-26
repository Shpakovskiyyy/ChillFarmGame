#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "UObject/SoftObjectPath.h"

#include "AnimalYard.h"
#include "CropGrowth.h"
#include "FarmHome.h"
#include "FarmInventory.h"
#include "FarmStation.h"
#include "FarmlandRevert.h"
#include "FarmTool.h"
#include "FishLog.h"
#include "MarketDay.h"
#include "MineFloor.h"
#include "SavedLand.h"
#include "TileData.h"
#include "VillageLife.h"
#include "WildSubsystem.h"

#include "FarmSaveGame.generated.h"


// A tile whose values differ from what generation made, as it is now.
USTRUCT()
struct FSavedTile
{
	GENERATED_BODY()

	UPROPERTY()
	FIntPoint Coordinates = FIntPoint::ZeroValue;

	UPROPERTY()
	FTileData Tile;

	// What generation had made here. After the generator changes, this tells whether the ground under the
	// change is still the same. Not generated (IsGenerated() is false) in saves made before this field.
	UPROPERTY()
	FTileData Generated;
};


// A planted crop. The type is stored as an asset path, so the save does not hold the asset itself.
USTRUCT()
struct FSavedCrop
{
	GENERATED_BODY()

	UPROPERTY()
	FIntPoint Coordinates = FIntPoint::ZeroValue;

	UPROPERTY()
	FSoftObjectPath Type;

	UPROPERTY()
	FCropState State;
};


// A tracked tile's farmland-revert state (UFarmlandRevertSubsystem). The stage is stored like
// every other enum: by name.
USTRUCT()
struct FSavedNeglect
{
	GENERATED_BODY()

	UPROPERTY()
	FIntPoint Coordinates = FIntPoint::ZeroValue;

	UPROPERTY()
	EFarmlandRevertStage Stage = EFarmlandRevertStage::Farmland;

	UPROPERTY()
	int32 Nights = 0;
};


// What a field was planted with last (CropRotation).
USTRUCT()
struct FSavedRotation
{
	GENERATED_BODY()

	UPROPERTY()
	FIntPoint Coordinates = FIntPoint::ZeroValue;

	UPROPERTY()
	FName LastCrop;

	UPROPERTY()
	int32 Repeats = 0;
};


// A pile of items. The crop, or the item type for goods, is stored as an asset path.
USTRUCT()
struct FSavedItemStack
{
	GENERATED_BODY()

	UPROPERTY()
	EItemKind Kind = EItemKind::Seed;

	UPROPERTY()
	FSoftObjectPath Crop;

	// The item type of goods, instead of a crop.
	UPROPERTY()
	FSoftObjectPath Item;

	// Normal in saves made before harvests had a quality.
	UPROPERTY()
	EHarvestQuality Quality = EHarvestQuality::Normal;

	UPROPERTY()
	int32 Count = 0;
};


// Something standing on a tile (UPlaceableSubsystem).
USTRUCT()
struct FSavedPlaceable
{
	GENERATED_BODY()

	UPROPERTY()
	FIntPoint Coordinates = FIntPoint::ZeroValue;

	UPROPERTY()
	FSoftObjectPath Type;

	// Honey, water, fuel or compost, by what it is.
	UPROPERTY()
	int32 Amount = 0;

	// What a preserve jar is making, and the nights until it is ready.
	UPROPERTY()
	FSoftObjectPath Crop;

	UPROPERTY()
	int32 NightsLeft = 0;

	// What waits in a compost bin, and the nights it has worked on it.
	UPROPERTY()
	int32 Waiting = 0;

	UPROPERTY()
	int32 NightsWorked = 0;

	// What a workshop is working on and for how long. Empty in saves made before there were workshops.
	UPROPERTY()
	FSoftObjectPath Item;

	UPROPERTY()
	int32 MinutesWorked = 0;
};


// How worn a walked tile is (UPathWearSubsystem).
USTRUCT()
struct FSavedPathWear
{
	GENERATED_BODY()

	UPROPERTY()
	FIntPoint Coordinates = FIntPoint::ZeroValue;

	UPROPERTY()
	int32 Wear = 0;
};


// A buff or debuff the farmer has (a UFarmerEffect class) and how long it still lasts, in clock hours.
USTRUCT()
struct FSavedFarmerEffect
{
	GENERATED_BODY()

	UPROPERTY()
	FSoftClassPath Effect;

	UPROPERTY()
	float HoursLeft = 0.f;
};


// What the shipping bin brought on one day.
USTRUCT()
struct FSavedEarning
{
	GENERATED_BODY()

	UPROPERTY()
	int32 Day = 0;

	UPROPERTY()
	int32 Amount = 0;
};


// What the farmer carries, their energy and effects, experience and tools, and the tool in their hand.
USTRUCT()
struct FSavedFarmer
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FSavedItemStack> Items;

	UPROPERTY()
	float Energy = 0.f;

	// Empty in saves made before effects existed.
	UPROPERTY()
	TArray<FSavedFarmerEffect> Effects;

	// -1 in saves made before money existed.
	UPROPERTY()
	int32 Money = INDEX_NONE;

	// 0 in saves made before there was a bank.
	UPROPERTY()
	int32 Savings = 0;

	UPROPERTY()
	int32 Debt = 0;

	// Sorted by day. Empty in saves made before earnings were kept: the milestones then count from 0.
	UPROPERTY()
	TArray<FSavedEarning> Earnings;

	UPROPERTY()
	EFarmTool SelectedTool = EFarmTool::Hand;

	UPROPERTY()
	FSoftObjectPath SelectedSeed;

	UPROPERTY()
	FSoftObjectPath SelectedItem;

	UPROPERTY()
	int32 Xp = 0;

	// Empty in saves made before fishing existed.
	UPROPERTY()
	FFishLog FishLog;

	UPROPERTY()
	int32 HoeLevel = 0;

	// -1 in saves made before tools wore out.
	UPROPERTY()
	int32 HoeDurability = INDEX_NONE;

	UPROPERTY()
	int32 CanLevel = 0;

	// 0 in saves made before these could be upgraded.
	UPROPERTY()
	int32 PickaxeLevel = 0;

	UPROPERTY()
	int32 AxeLevel = 0;

	UPROPERTY()
	int32 BackpackLevel = 0;

	// -1 in saves made before the can ran out.
	UPROPERTY()
	int32 CanWater = INDEX_NONE;
};


// Moving items between an inventory and a save. Crops and item types are stored by asset path; a stack whose
// asset is gone is dropped and counted.
namespace FarmSave
{
	CHILLFARMGAME_API const UCropType* ResolveCrop(const FSoftObjectPath& InPath);
	CHILLFARMGAME_API const UItemType* ResolveItem(const FSoftObjectPath& InPath);
	CHILLFARMGAME_API void SaveItems(const FFarmInventory& InInventory, TArray<FSavedItemStack>& OutStacks);
	// Replaces the inventory's contents. Returns how many stacks were dropped.
	CHILLFARMGAME_API int32 LoadItems(const TArray<FSavedItemStack>& InStacks, FFarmInventory& OutInventory);
}


// One saved farm.
//
// The map itself is not saved: it is regenerated from the seed, which gives the same tiles every time
// (the determinism spec guards that). What is saved is what the player changed on top of it, plus a
// fingerprint of the generated map. When the same seed gives another map later, because generation
// changed, the changes are carried over tile by tile (see FarmSaveMigration); a save from another seed
// or map size is refused.
//
// Values are tagged properties, so fields can be added later without breaking older saves; enums are
// stored by name.
UCLASS()
class CHILLFARMGAME_API UFarmSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	// Bumped when a change makes older saves mean something else. Saves from a newer version are refused.
	static constexpr int32 CurrentVersion = 1;

	UPROPERTY()
	int32 Version = CurrentVersion;

	// Which map the save belongs to. The same hash is the same map. With another hash, the same seed and
	// size mean the same world from a changed generator.
	UPROPERTY()
	int32 WorldSeed = 0;

	UPROPERTY()
	FIntPoint MapSize = FIntPoint::ZeroValue;

	// Hash of the tiles as generation left them (see UFarmSaveSubsystem::GetGeneratedMapHash).
	UPROPERTY()
	uint32 MapHash = 0;

	// TileGeneration::WorldVersion of the generator that made the map. 0 in saves from before it existed.
	UPROPERTY()
	int32 GenerationVersion = 0;

	// Where the home is, for a farm older than farm regions. Unset in every other save.
	UPROPERTY()
	FFarmHome Home;

	// Tiles that differ from the generated map: tilled, watered, later built on.
	UPROPERTY()
	TArray<FSavedTile> Tiles;

	// Farmland neglect counts, one per tracked tile. Empty in saves made before this field existed;
	// loading such a save starts every count at zero.
	UPROPERTY()
	TArray<FSavedNeglect> Neglect;

	UPROPERTY()
	TArray<FSavedCrop> Crops;

	// Empty in saves made before crops were rotated: every field then starts afresh.
	UPROPERTY()
	TArray<FSavedRotation> Rotation;

	UPROPERTY()
	int32 Day = 1;

	UPROPERTY()
	float SecondsIntoDay = 0.f;

	UPROPERTY()
	bool bHasPlayer = false;

	UPROPERTY()
	FTransform PlayerTransform;

	// False in saves made before the inventory existed: the farmer then keeps what they have.
	UPROPERTY()
	bool bHasFarmer = false;

	UPROPERTY()
	FSavedFarmer Farmer;

	// What the player built. Empty in saves made before there was anything to place, like the wear below.
	UPROPERTY()
	TArray<FSavedPlaceable> Placeables;

	UPROPERTY()
	TArray<FSavedPathWear> PathWear;

	// What is in the shipping bin, not sold yet.
	UPROPERTY()
	TArray<FSavedItemStack> ShippingBin;

	// The produce the market remembers buying. Empty in saves made before prices moved: full prices.
	UPROPERTY()
	TArray<FSavedItemStack> RecentlySold;

	// The henhouse, its animals and the dog. Not built and empty in saves made before animals existed.
	UPROPERTY()
	FAnimalYard Yard;

	// Felled trees, picked bushes and today's forage.
	UPROPERTY()
	FSavedWild Wild;

	// Friendships and what was done for the village. Empty in saves made before it had people to talk to.
	UPROPERTY()
	FVillageLife Village;

	// Days in a row something was shipped.
	UPROPERTY()
	int32 ShippingStreak = 0;

	// The land around the player, for the main menu only. Loading does not read it.
	UPROPERTY()
	FSavedLand Land;

	// The first bank of every repaired bridge. Empty in saves made before there were bridges.
	UPROPERTY()
	TArray<FIntPoint> RepairedBridges;

	// Never visited in saves made before there was a mine.
	UPROPERTY()
	FSavedMine Mine;

	// Nothing rented in saves made before there was a market.
	UPROPERTY()
	FSavedMarket Market;

	// The lots of the bed, the bin, the stall, the workbench and the bank (UStationPlaces). Empty in saves made before
	// they were kept.
	UPROPERTY()
	TMap<EFarmStationKind, FIntPoint> Stations;
};
