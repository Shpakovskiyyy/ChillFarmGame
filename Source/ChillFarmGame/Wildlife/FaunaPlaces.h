#pragma once

#include "CoreMinimal.h"

#include "FaunaGround.h"
#include "FaunaSpecies.h"


// Where the wild animals are: pure rules over the world seed, the tile grid, the day and the clock. Nothing
// is saved, and the same inputs give the same animals.
//
// The map is cut into cells. A species has a group in a cell or it does not, for good (its territory). Where
// in the cell the group lives, how many it counts and whether it shows up at all change with the day, and
// through the day it moves on every few hours.

// Which group: a species (FaunaSpecies::GetAll) and a map cell.
struct FFaunaKey
{
	int32 Species = INDEX_NONE;
	FIntPoint Cell = FIntPoint::ZeroValue;

	bool operator==(const FFaunaKey& InOther) const { return Species == InOther.Species && Cell == InOther.Cell; }
};

inline uint32 GetTypeHash(const FFaunaKey& InKey)
{
	return HashCombine(GetTypeHash(InKey.Species), GetTypeHash(InKey.Cell));
}

// One day's group.
struct FFaunaGroupPlan
{
	FFaunaKey Key;
	// The tile it lives around today.
	FIntPoint Home = FIntPoint::NoneValue;
	int32 Count = 0;
	// For what differs between groups: sizes, habits, hours.
	uint32 Seed = 0;
};

enum class EFaunaActivity : uint8
{
	// Not about.
	Away,
	// Feeding and moving.
	Busy,
	Resting,
};

// The time and weather the animals go by.
struct FFaunaMoment
{
	int32 Day = 1;
	float Hour = 12.f;
	bool bRaining = false;
	bool bStorm = false;
};

namespace FaunaPlaces
{
	inline constexpr int32 CellTiles = 32;

	// The share of days a group is elsewhere.
	inline constexpr float AbsentShare = 0.15f;

	// A well-mixed number in 0..1 for up to four numbers, the same on every run.
	CHILLFARMGAME_API float Roll(int32 InSeed, int32 InA, int32 InB, int32 InC);

	// Whether a species can live on a tile: its biome and height, the water it needs, and no people near.
	CHILLFARMGAME_API bool Suits(const FFaunaGround& InGround, const FFaunaSpecies& InSpecies, const FIntPoint& InTile);

	// The group a cell has today. Unset when the species has no territory there, is elsewhere today, or the
	// cell holds no tile that suits it.
	CHILLFARMGAME_API TOptional<FFaunaGroupPlan> GetGroup(const FFaunaGround& InGround, int32 InWorldSeed, int32 InDay, const FFaunaKey& InKey);

	// What a group does at a moment. Each group keeps the hours a little differently. A storm changes nothing
	// here: they take cover rather than go (but the songbirds' own hours keep them out of rain).
	CHILLFARMGAME_API EFaunaActivity GetActivity(const FFaunaSpecies& InSpecies, uint32 InGroupSeed, const FFaunaMoment& InMoment);

	// Which stretch of the day it is, from 0 at dawn. Each lasts 1.5 to 3.5 clock hours, differently for each
	// group and day.
	CHILLFARMGAME_API int32 GetLeg(uint32 InGroupSeed, int32 InDay, float InHour);

	// Where the group is during a stretch: Home at dawn, later a tile it can walk or swim to from there.
	CHILLFARMGAME_API FIntPoint GetSpot(const FFaunaGround& InGround, const FFaunaGroupPlan& InPlan, int32 InDay, int32 InLeg);

	// Whether a member can sit out a storm on a tile: beside a tree or a rock, or for swimmers close to the bank.
	CHILLFARMGAME_API bool IsCover(const FFaunaGround& InGround, const FFaunaSpecies& InSpecies, const FIntPoint& InTile);

	// The nearest cover to InFrom, or InFrom when there is none. With a farmer (world XY) it is one they can get
	// to without coming as near as they would flee from.
	CHILLFARMGAME_API FIntPoint GetCover(const FFaunaGround& InGround, const FFaunaSpecies& InSpecies, const FIntPoint& InFrom,
		const TOptional<FVector2D>& InFarmer = {});

	// What a species moves on.
	CHILLFARMGAME_API EFaunaFooting GetFooting(const FFaunaSpecies& InSpecies);
}
