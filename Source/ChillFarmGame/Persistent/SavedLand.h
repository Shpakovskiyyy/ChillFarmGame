#pragma once

#include "CoreMinimal.h"

#include "FarmStation.h"
#include "ResourceType.h"
#include "TileData.h"
#include "VillageLayout.h"

#include "SavedLand.generated.h"

class FTileGrid;


// A station as it stood when the farm was saved.
USTRUCT()
struct FSavedLandStation
{
	GENERATED_BODY()

	UPROPERTY()
	EFarmStationKind Kind = EFarmStationKind::ShippingBin;

	UPROPERTY()
	FTransform Transform;
};


// FVillageBuilding for a save.
USTRUCT()
struct FSavedLandBuilding
{
	GENERATED_BODY()

	UPROPERTY()
	EVillageBuildingKind Kind = EVillageBuildingKind::Well;

	UPROPERTY()
	FIntPoint NW = FIntPoint::ZeroValue;

	UPROPERTY()
	FIntPoint Size = FIntPoint::ZeroValue;

	UPROPERTY()
	ETileDirection Facing = ETileDirection::South;
};


// FVillagePlan for a save.
USTRUCT()
struct FSavedLandVillage
{
	GENERATED_BODY()

	UPROPERTY()
	FIntPoint Centre = FIntPoint::ZeroValue;

	// The one near the farm, whose people can be talked to.
	UPROPERTY()
	bool bHome = false;

	UPROPERTY()
	TArray<FSavedLandBuilding> Buildings;
};


// FBridgeSite for a save, and whether it is repaired.
USTRUCT()
struct FSavedLandBridge
{
	GENERATED_BODY()

	UPROPERTY()
	FIntPoint First = FIntPoint::ZeroValue;

	UPROPERTY()
	FIntPoint Along = FIntPoint(1, 0);

	UPROPERTY()
	int32 Length = 1;

	UPROPERTY()
	bool bRepaired = false;
};


// The land around the player as it looked when the farm was saved: the picture behind the main menu.
//
// Loading the farm never reads it, the map comes from the seed. It is only here so the menu can show
// the place without generating the world, and a save without it (or one it cannot read) is as good as before.
USTRUCT()
struct FSavedLand
{
	GENERATED_BODY()

	// The whole map's layout, so every saved coordinate means the same place as in the game.
	UPROPERTY()
	FIntPoint MapSize = FIntPoint::ZeroValue;

	UPROPERTY()
	float TileSize = 0.f;

	UPROPERTY()
	float LevelHeight = 0.f;

	UPROPERTY()
	FVector Origin = FVector::ZeroVector;

	// The tiles held: [First, End).
	UPROPERTY()
	FIntPoint First = FIntPoint::ZeroValue;

	UPROPERTY()
	FIntPoint End = FIntPoint::ZeroValue;

	// The types of the resources in Data, by index.
	UPROPERTY()
	TArray<FSoftObjectPath> ResourceTypes;

	// The tiles row by row and then the resources, compressed (SavedLand::Pack).
	UPROPERTY()
	TArray<uint8> Data;

	UPROPERTY()
	int32 DataSize = 0;

	UPROPERTY()
	TArray<FSavedLandStation> Stations;

	UPROPERTY()
	TArray<FSavedLandVillage> Villages;

	UPROPERTY()
	TArray<FSavedLandBridge> Bridges;

	// Empty in saves made before the menu showed the farm.
	bool IsEmpty() const { return Data.IsEmpty(); }
	bool Contains(const FIntPoint& InTile) const
	{
		return InTile.X >= First.X && InTile.Y >= First.Y && InTile.X < End.X && InTile.Y < End.Y;
	}
};


namespace SavedLand
{
	// Tiles along the edge of a chunk of the ground, as ATileWorldGenerator draws it.
	inline constexpr int32 ChunkTiles = 32;

	// Chunks kept on each side of the player's: the ones ATileVisualGrid draws, and one more its meshes look into.
	inline constexpr int32 ChunksAround = 4;

	// The whole chunks around a tile, cut off at the map's edges: first tile and the one past the last.
	CHILLFARMGAME_API FIntRect GetWindow(const FIntPoint& InMapSize, const FIntPoint& InCentre);

	// Fills the layout, the tiles and the resources of the window.
	CHILLFARMGAME_API void Pack(const FTileGrid& InGrid, const TMap<FIntPoint, FTileResource>& InResources, const FIntRect& InWindow, FSavedLand& OutLand);

	// A map of the full size with only the window's tiles, the rest not generated, and the window's resources.
	// False when the save holds no land or it does not add up.
	CHILLFARMGAME_API bool Unpack(const FSavedLand& InLand, FTileGrid& OutGrid, TArray<FTileResource>& OutResources);
}
