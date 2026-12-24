#pragma once

#include "CoreMinimal.h"

#include "EBiomeType.h"
#include "FarmCalendar.h"
#include "WildlifeRules.h"


// The wild animals as data. Another species is an entry in the table in the .cpp.
//
// Butterflies and fireflies are not here: they are looks of the sky (WildlifeRules, Fireflies).

// How a species moves and gets away.
enum class EFaunaKind : uint8
{
	// Walks the land and runs off.
	Walker,
	// Small and quick, bolts in zig-zags.
	Hopper,
	// On the water: paddles off, and takes wing when pressed.
	Swimmer,
	// Feeds on the ground and flies up.
	Flyer,
	// Sits at the shore and leaps into the water.
	Diver,
};

// Where a species lives, as to water.
enum class EFaunaWater : uint8
{
	DryLand,
	OnWater,
	Shore,
};

// Clock hours from From up to, not including, To (6 to 26, as FarmCalendar::ToClockHour).
struct FFaunaHours
{
	float From = 0.f;
	float To = 0.f;

	bool Contains(float InHour) const { return InHour >= From && InHour < To; }
};

// The placeholder's building blocks.
enum class EFaunaShape : uint8
{
	Ball,
	Rod,
	Cone,
};

// What a part hangs on, so it can move.
enum class EFaunaJoint : uint8
{
	Body,
	Head,
	Leg,
	Wing,
};

// Which members of a group have a part.
enum class EFaunaWho : uint8
{
	All,
	// The first of the group only (the stag's antlers).
	First,
	Even,
	Odd,
};

struct FFaunaPart
{
	EFaunaJoint Joint = EFaunaJoint::Body;
	EFaunaShape Shape = EFaunaShape::Ball;
	// Centimetres. Body parts are placed from the feet, head parts from the neck (FFaunaSpecies::Neck). A leg's
	// offset is its hip and a wing's its shoulder.
	FVector Offset = FVector::ZeroVector;
	// Centimetres along X (ahead), Y and Z. A wing reaches Size.Y out from its shoulder, a leg Size.Z down.
	FVector Size = FVector::OneVector;
	FLinearColor Color = FLinearColor::White;
	float Pitch = 0.f;
	EFaunaWho Who = EFaunaWho::All;
};

struct FFaunaSpecies
{
	FName Id;
	EFaunaKind Kind = EFaunaKind::Walker;
	EFaunaWater Water = EFaunaWater::DryLand;

	// Bits of 1 << EBiomeType and of 1 << EFarmSeason.
	uint8 Biomes = 0;
	uint8 Seasons = 0;
	// The highest ground it lives on, in levels.
	int32 MaxLevel = 255;

	// The share of map cells with a group of them in their range (FaunaPlaces::CellTiles).
	float Chance = 0.f;
	int32 MinCount = 1;
	int32 MaxCount = 1;
	// The share of groups smaller than the others (fawns).
	float YoungShare = 0.f;

	// When they are about, and when of that they feed and move; the rest of it they rest. Unused with SharedHours.
	FFaunaHours Out[2];
	FFaunaHours Feeding[2];
	// Songbirds and frogs keep the hours of the ones already in the game.
	TOptional<ECreature> SharedHours;

	// How far from farmland, buildings and fences they live, in tiles.
	int32 KeepAwayTiles = 0;
	// How far from each other they stand and how far the group moves about in a day, in tiles.
	int32 SpreadTiles = 2;
	int32 RangeTiles = 8;
	// How far a scared one looks for a way out, in tiles.
	int32 FleeTiles = 12;

	// Centimetres from the farmer: it looks up, it flees from someone walking, and from someone running.
	float NoticeDistance = 0.f;
	float WalkScare = 0.f;
	float RunScare = 0.f;

	// Centimetres per second.
	float WalkSpeed = 0.f;
	float FleeSpeed = 0.f;

	// The placeholder: parts, where the head turns, and how far the body sinks when it lies down.
	FVector Neck = FVector::ZeroVector;
	float RestDrop = 0.f;
	TArray<FFaunaPart> Parts;
	// The small ones are drawn larger than life, to be seen from the game's camera. The parts are life size.
	float DrawScale = 1.f;

	bool LivesIn(EBiomeType InBiome) const { return (Biomes & (1 << static_cast<uint8>(InBiome))) != 0; }
	bool IsAboutIn(EFarmSeason InSeason) const { return (Seasons & (1 << static_cast<uint8>(InSeason))) != 0; }
};

namespace FaunaSpecies
{
	CHILLFARMGAME_API TConstArrayView<FFaunaSpecies> GetAll();

	// INDEX_NONE for a name that is not in the table. Case does not matter.
	CHILLFARMGAME_API int32 Find(FName InId);
}
