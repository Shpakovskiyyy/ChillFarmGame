#pragma once

#include "CoreMinimal.h"

// A house the farmer can walk into, as plain boxes: its parts, and which of them make way for the camera.
// For trying out size and camera; nothing of it is saved. Pure rules, no world.
//
// The house's own space: the middle of its ground is the origin and the door is in the +Y wall, as in the models.
namespace WalkInHouse
{
	inline constexpr double WallThickness = 20.0;
	inline constexpr double FloorHeight = 20.0; // Above the ground, a small step for the farmer.
	inline constexpr double WallHeight = 260.0; // Above the floor.
	inline constexpr double LowWallHeight = 60.0; // What stays of a wall that makes way.
	inline constexpr double DoorWidth = 130.0;
	inline constexpr double DoorHeight = 215.0;
	inline constexpr double RoofPitch = 38.0; // Degrees.

	// Made by -run=HouseSetup. ShownParameter goes from 1, solid, to 0, gone.
	inline const TCHAR* const FadeMaterialPath = TEXT("/Game/ChillFarmGame/Rendering/M_HouseFade.M_HouseFade");
	inline const FName ColorParameter = TEXT("Color");
	inline const FName ShownParameter = TEXT("Shown");

	// The farmer has to be this far out before the house closes again, so it does not flicker in the doorway.
	inline constexpr double LeaveMargin = 40.0;

	enum class EPart : uint8
	{
		Floor,
		LowWall,
		HighWall, // Goes when its wall is between the camera and the room.
		Roof,
		Furniture,
		Lamp // The glass of the lamp on the table. It glows when it gets dark.
	};

	enum class ESide : uint8 { Front, Back, Left, Right }; // +Y, -Y, -X, +X

	struct FHousePart
	{
		EPart Part = EPart::Floor;
		ESide Side = ESide::Front; // Walls only.
		FVector Centre = FVector::ZeroVector;
		FVector HalfSize = FVector::ZeroVector;
		double Roll = 0.0; // Degrees around X, for the roof.
		FLinearColor Color = FLinearColor::White;
	};

	// Every part of a house InTiles tiles wide and deep.
	TArray<FHousePart> MakeParts(int32 InTiles, double InTileSize);

	// Where the light of the lamp comes from: above the table and towards the middle, so no wall takes most of it.
	FVector GetLightSpot(int32 InTiles, double InTileSize);

	// Half the width of the house, walls included.
	double GetHalfWidth(int32 InTiles, double InTileSize);

	// Whether the farmer at InFarmer counts as inside. bInWasInside keeps them inside for LeaveMargin longer.
	bool IsInside(const FVector& InFarmer, double InHalfWidth, bool bInWasInside);

	// Whether a part makes way for a camera at InCamera while the farmer is inside.
	bool MakesWay(EPart InPart, ESide InSide, const FVector& InCamera, double InHalfWidth);
}
