#pragma once

#include "CoreMinimal.h"

class FTileGrid;


// What the farmer behind the menu does. In the order they are looked for.
enum class EMenuActivity : uint8
{
	// At a ripe crop.
	Harvest,
	// At a crop that still grows.
	Water,
	// Fishing at the water's edge.
	Shore,
	Rest,
};


// Where the farmer stands behind the menu and from where they are seen.
struct FMenuFarmView
{
	FIntPoint Tile = FIntPoint::ZeroValue;
	EMenuActivity Activity = EMenuActivity::Rest;

	// Towards the crop or the water. Zero while resting.
	FIntPoint Look = FIntPoint::ZeroValue;

	// The scene's yaw: the camera stands behind the farmer along it (MenuFarmRules::CameraOffset).
	double Yaw = 0.0;
};


// The land around the saved player as the rules read it.
struct FMenuFarmGround
{
	const FTileGrid& Grid;

	// Tile -> whether it is ripe.
	TMap<FIntPoint, bool> Crops;

	// Tiles worth having in the picture: crops, stations, what the player built, village buildings.
	TArray<FIntPoint> Sights;

	// Tall enough to hide the signpost and the farmer's legs.
	TSet<FIntPoint> Weeds;

	// Every tile under a giant crop, which is taller than the farmer.
	TSet<FIntPoint> Giants;

	// Banks and water of the bridges. Nobody stands there or fishes under the deck.
	TSet<FIntPoint> Bridges;

	// Nobody waters in the rain.
	bool bRaining = false;
};


// Finds a place for the menu's farmer and camera on the saved land. Pure rules over the tile grid.
namespace MenuFarmRules
{
	// The camera against the farmer, as the placed scenes have it: the farmer right of the middle, room for the
	// signpost on the left. Yaw and pitch in degrees.
	inline const FVector CameraOffset(-900.0, 0.0, 110.0);
	inline constexpr double CameraYaw = -8.0;
	inline constexpr double CameraPitch = -2.0;

	// How far from the player the farmer may stand, in tiles.
	inline constexpr int32 SearchRadius = 6;

	// With giant crops in every nearer view.
	inline constexpr int32 WideSearchRadius = 14;

	inline constexpr int32 NumDirections = 16;

	// The time of day to show, as UDayCycleSubsystem counts it. The game saves itself at 6:00, before the sun is
	// up, so a save from before sunrise is shown a little after it. Any other time stays.
	CHILLFARMGAME_API float GetShownTimeOfDay01(float InSaved, float InSunriseHour);

	// Level ground the farmer can stand on: no water, slope, crop or anything else on it.
	CHILLFARMGAME_API bool CanStand(const FMenuFarmGround& InGround, const FIntPoint& InTile);

	// Nothing between the camera and a farmer on this tile, nor where the signpost goes.
	CHILLFARMGAME_API bool IsClear(const FMenuFarmGround& InGround, const FIntPoint& InTile, double InYaw);

	// How high something at a place may reach, against the ground the farmer stands on, before it hides the
	// signpost or the farmer. The place is ahead of the camera and to its right. Unset where it hides neither.
	CHILLFARMGAME_API TOptional<double> GetCoverLimit(const FVector2D& InFromCamera);

	// The same for a place in the world, against the view's camera.
	CHILLFARMGAME_API TOptional<double> GetCoverLimit(const FVector2D& InPlace, const FVector2D& InFarmer, double InYaw);

	// Tiles of open water in front of the farmer, up to MaxCast.
	inline constexpr int32 MaxCast = 4;
	CHILLFARMGAME_API int32 GetCastLength(const FTileGrid& InGrid, const FIntPoint& InTile, const FIntPoint& InLook);

	// Whether the camera sees a float on this water tile: no bank before it, not behind the signpost or the farmer.
	CHILLFARMGAME_API bool IsFloatSeen(const FTileGrid& InGrid, const FIntPoint& InTile, const FIntPoint& InCast, double InYaw);

	// The nearest water tile where the float is seen, over open water and not far from where the farmer looks. Water a
	// level below its bank needs a long cast: the bank hides all that is near it. Unset when there is none.
	inline constexpr int32 MaxSeenCast = 12;
	CHILLFARMGAME_API TOptional<FIntPoint> FindSeenCast(const FTileGrid& InGrid, const FIntPoint& InTile, const FIntPoint& InLook, double InYaw);

	// The water tile the float lies on: where it is seen, else straight ahead.
	CHILLFARMGAME_API FIntPoint GetCastTile(const FTileGrid& InGrid, const FIntPoint& InTile, const FIntPoint& InLook, double InYaw);

	// The best view near the player's tile, by activity first, then one without the map's edge in it, then by what
	// it shows and how near it is.
	// Unset when there is no clear one.
	CHILLFARMGAME_API TOptional<FMenuFarmView> FindView(const FMenuFarmGround& InGround, const FIntPoint& InPlayer);
}
