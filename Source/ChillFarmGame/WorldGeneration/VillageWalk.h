#pragma once

#include "CoreMinimal.h"

class FTileGrid;

// A way from one tile to another. Tiles leaves out the first tile and ends with the last one.
struct CHILLFARMGAME_API FVillageRoute
{
	bool bFound = false;
	TArray<FIntPoint> Tiles;
};

// How villagers get from place to place: pure rules over the tile grid and the clock.
namespace VillageWalk
{
	// The cheapest way between two tiles, in eight directions. Villagers prefer roads, keep off farmland where
	// they can, walk around whatever is Occupied and never cut a corner. The two ends may be Occupied themselves.
	// The search goes InMargin tiles around the two, so a way that needs a longer detour is not found.
	inline constexpr int32 SearchMargin = 48;
	CHILLFARMGAME_API FVillageRoute FindRoute(const FTileGrid& InGrid, const FIntPoint& InFrom, const FIntPoint& InTo, int32 InMargin = SearchMargin);

	// Whether someone can walk over a tile: land with nothing on it.
	CHILLFARMGAME_API bool IsFree(const FTileGrid& InGrid, const FIntPoint& InTile);

	// How long before their shop opens a villager sets out, in clock hours. An estimate from the distance, with
	// some to spare, and never so long that it takes up a lunch break. 0 while the clock is stopped.
	CHILLFARMGAME_API float GetLeadHours(const FIntPoint& InFrom, const FIntPoint& InTo, float InTileSize, float InSpeed,
		float InDelaySeconds, float InSecondsPerHour);

	// Whether the clock was set rather than ran on: a loaded save, a night slept through, a debug command.
	CHILLFARMGAME_API bool IsClockJump(int32 InLastDay, float InLastHour, int32 InDay, float InHour, float InElapsedHours);

	// Centimetres per second. Everyone has a pace of their own, so two who leave one house drift apart.
	CHILLFARMGAME_API float GetSpeed(int32 InVillager);

	// Seconds a villager waits before setting out, so that two do not leave one door as one.
	CHILLFARMGAME_API float GetDelaySeconds(int32 InVillager);

	// Never leave for work earlier than this many clock hours ahead.
	inline constexpr float MaxLeadHours = 0.5f;

	// A walker stops for a farmer this near, for so long, and stops again once the farmer has been this far away.
	inline constexpr double MeetDistance = 200.0;
	inline constexpr double PartDistance = 320.0;
	inline constexpr float PatienceSeconds = 8.f;
}

// Someone walking along points on the ground. Knows nothing of tiles, meshes or the world.
class CHILLFARMGAME_API FVillagerWalk
{
public:
	// Stands at a point, going nowhere.
	void Place(const FVector2D& InLocation);

	// Sets out from where they are now along the points, after a delay.
	void Start(TArray<FVector2D> InPoints, float InDelaySeconds = 0.f);

	// Walks on for some time. InFarmer is where the farmer is, if anywhere near enough to be met.
	void Advance(float InSeconds, float InSpeed, const TOptional<FVector2D>& InFarmer = {});

	const FVector2D& GetLocation() const { return Location; }
	// The direction of the last step, zero before the first one.
	const FVector2D& GetHeading() const { return Heading; }
	// The points still ahead, the next one first.
	TConstArrayView<FVector2D> GetAhead() const { return MakeArrayView(Points).RightChop(Next); }

	bool IsWalking() const { return Next < Points.Num(); }
	// Has somewhere to go but has not set out.
	bool IsWaiting() const { return IsWalking() && Delay > 0.f; }
	// Stopped on the way for the farmer.
	bool IsMeeting() const { return bMeeting; }

private:
	FVector2D Location = FVector2D::ZeroVector;
	FVector2D Heading = FVector2D::ZeroVector;
	TArray<FVector2D> Points;
	int32 Next = 0;
	float Delay = 0.f;
	float Waited = 0.f;
	bool bMeeting = false;
};
