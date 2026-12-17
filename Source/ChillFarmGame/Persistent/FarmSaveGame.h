#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "UObject/SoftObjectPath.h"

#include "CropGrowth.h"
#include "FarmInventory.h"
#include "FarmlandRevert.h"
#include "FarmTool.h"
#include "TileData.h"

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


// A pile of items. The crop is stored as an asset path, like a planted crop's type.
USTRUCT()
struct FSavedItemStack
{
	GENERATED_BODY()

	UPROPERTY()
	EItemKind Kind = EItemKind::Seed;

	UPROPERTY()
	FSoftObjectPath Crop;

	UPROPERTY()
	int32 Count = 0;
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

	UPROPERTY()
	EFarmTool SelectedTool = EFarmTool::Hand;

	UPROPERTY()
	FSoftObjectPath SelectedSeed;

	UPROPERTY()
	int32 Xp = 0;

	UPROPERTY()
	int32 HoeLevel = 0;

	// -1 in saves made before tools wore out.
	UPROPERTY()
	int32 HoeDurability = INDEX_NONE;

	UPROPERTY()
	int32 CanLevel = 0;

	// -1 in saves made before the can ran out.
	UPROPERTY()
	int32 CanWater = INDEX_NONE;
};


// Moving items between an inventory and a save. Crops are stored by asset path; a stack whose crop
// asset is gone is dropped and counted.
namespace FarmSave
{
	CHILLFARMGAME_API const UCropType* ResolveCrop(const FSoftObjectPath& InPath);
	CHILLFARMGAME_API void SaveItems(const FFarmInventory& InInventory, TArray<FSavedItemStack>& OutStacks);
	// Replaces the inventory's contents. Returns how many stacks were dropped.
	CHILLFARMGAME_API int32 LoadItems(const TArray<FSavedItemStack>& InStacks, FFarmInventory& OutInventory);
}


// One saved farm.
//
// The map itself is not saved: it is regenerated from the seed, which gives the same tiles every time
// (the determinism spec guards that). What is saved is what the player changed on top of it, plus a
// fingerprint of the generated map, so a save is never put onto a map it was not made on.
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

	// Which map the save belongs to. The seed and size are for messages; the hash decides.
	UPROPERTY()
	int32 WorldSeed = 0;

	UPROPERTY()
	FIntPoint MapSize = FIntPoint::ZeroValue;

	// Hash of the tiles as generation left them (see UFarmSaveSubsystem::GetGeneratedMapHash).
	UPROPERTY()
	uint32 MapHash = 0;

	// Tiles that differ from the generated map: tilled, watered, later built on.
	UPROPERTY()
	TArray<FSavedTile> Tiles;

	// Farmland neglect counts, one per tracked tile. Empty in saves made before this field existed;
	// loading such a save starts every count at zero.
	UPROPERTY()
	TArray<FSavedNeglect> Neglect;

	UPROPERTY()
	TArray<FSavedCrop> Crops;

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

	// What is in the shipping bin, not sold yet.
	UPROPERTY()
	TArray<FSavedItemStack> ShippingBin;
};
