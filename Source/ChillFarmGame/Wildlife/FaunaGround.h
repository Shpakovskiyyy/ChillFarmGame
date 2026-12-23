#pragma once

#include "CoreMinimal.h"

class FTileGrid;


// The land as a wild animal sees it. Pure: the grid, and the caller says what people have put on it.
struct FFaunaGround
{
	const FTileGrid& Grid;
	// Buildings, fences and other placed things, doors and wells. Trees and rocks are not among them: they are
	// Occupied tiles that nobody made.
	TFunctionRef<bool(const FIntPoint&)> IsManMade;
};

// What an animal moves on.
enum class EFaunaFooting : uint8
{
	Land,
	Water,
};

namespace FaunaGround
{
	// Whether a tile is closed to every animal: off the map, farmland, or something standing on it.
	CHILLFARMGAME_API bool IsBlocked(const FFaunaGround& InGround, const FIntPoint& InTile);

	CHILLFARMGAME_API bool CanStand(const FFaunaGround& InGround, const FIntPoint& InTile, EFaunaFooting InFooting);

	// A step to one of the eight tiles around. On land it takes slopes but no cliffs, on water it keeps the
	// level (no swimming up a waterfall). A slanted step needs both tiles beside it, so no corner is cut.
	CHILLFARMGAME_API bool CanStep(const FFaunaGround& InGround, const FIntPoint& InFrom, const FIntPoint& InTo, EFaunaFooting InFooting);

	// No farmland and nothing man-made within the radius.
	CHILLFARMGAME_API bool IsClearOfPeople(const FFaunaGround& InGround, const FIntPoint& InTile, int32 InRadius);

	// Whether one of the four tiles beside it is water.
	CHILLFARMGAME_API bool HasWaterBeside(const FFaunaGround& InGround, const FIntPoint& InTile);

	// Whether a tree, bush or rock stands on one of the eight tiles around.
	CHILLFARMGAME_API bool HasCover(const FFaunaGround& InGround, const FIntPoint& InTile);

	// How many water tiles lie within the radius, itself included.
	CHILLFARMGAME_API int32 CountWater(const FFaunaGround& InGround, const FIntPoint& InTile, int32 InRadius);
}

// Where an animal can get to from a tile within a radius, and the way there.
class CHILLFARMGAME_API FFaunaField
{
public:
	// InIsShunned tiles are not walked into.
	void Build(const FFaunaGround& InGround, const FIntPoint& InFrom, int32 InRadius, EFaunaFooting InFooting,
		TFunctionRef<bool(const FIntPoint&)> InIsShunned);
	void Build(const FFaunaGround& InGround, const FIntPoint& InFrom, int32 InRadius, EFaunaFooting InFooting);

	bool Reaches(const FIntPoint& InTile) const;
	// The steps from the first tile to this one, without the first. Empty when there is no way.
	TArray<FIntPoint> PathTo(const FIntPoint& InTile) const;
	// Every tile that can be got to, the nearest first; the first tile leads.
	TConstArrayView<FIntPoint> GetReached() const { return Reached; }

private:
	int32 ToIndex(const FIntPoint& InTile) const;

	FIntPoint Min = FIntPoint::ZeroValue;
	int32 Side = 0;
	// For each tile of the square, the index in Reached of the tile it was entered from. INDEX_NONE: not reached.
	TArray<int32> Entered;
	TArray<int32> Parents;
	TArray<FIntPoint> Reached;
};
