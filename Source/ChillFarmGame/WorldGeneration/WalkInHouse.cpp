#include "WalkInHouse.h"

namespace WalkInHouse
{
	namespace
	{
		constexpr double WindowWidth = 140.0;
		constexpr double WindowBottom = 95.0;
		constexpr double WindowTop = 195.0;
		constexpr double Overhang = 40.0;
		constexpr double RoofThickness = 16.0;
		constexpr int32 GableSteps = 7;

		const FLinearColor FloorColor(0.24f, 0.13f, 0.06f);
		const FLinearColor BaseColor(0.28f, 0.27f, 0.25f);
		const FLinearColor PlasterColor(0.62f, 0.54f, 0.40f);
		const FLinearColor RoofColor(0.33f, 0.08f, 0.05f);
		const FLinearColor WoodColor(0.30f, 0.16f, 0.07f);
		const FLinearColor ClothColor(0.16f, 0.26f, 0.30f);
		const FLinearColor IronColor(0.07f, 0.07f, 0.08f);
		const FLinearColor GlassColor(0.55f, 0.50f, 0.38f);

		constexpr double TableHeight = 75.0;

		// Against the left wall with a chair at each end, so it takes the same width in every size.
		FVector2D GetTableSpot(double InInnerHalf) { return FVector2D(-InInnerHalf + 45.0, InInnerHalf * 0.35); }

		// A stretch of wall. InFrom and InTo run along the wall, the heights count from the floor.
		void AddWall(TArray<FHousePart>& OutParts, ESide InSide, double InHalfWidth, double InFrom, double InTo, double InBottom, double InTop)
		{
			const auto bAlongX = InSide == ESide::Front || InSide == ESide::Back;
			const auto Sign = InSide == ESide::Front || InSide == ESide::Right ? 1.0 : -1.0;
			const auto Out = Sign * (InHalfWidth - WallThickness / 2.0);
			const auto Along = (InFrom + InTo) / 2.0;
			const auto HalfLength = (InTo - InFrom) / 2.0;

			FHousePart Wall;
			Wall.Part = InBottom < LowWallHeight ? EPart::LowWall : EPart::HighWall;
			Wall.Side = InSide;
			const auto Z = FloorHeight + (InBottom + InTop) / 2.0;
			const auto HalfHeight = (InTop - InBottom) / 2.0;
			Wall.Centre = bAlongX ? FVector(Along, Out, Z) : FVector(Out, Along, Z);
			Wall.HalfSize = bAlongX ? FVector(HalfLength, WallThickness / 2.0, HalfHeight) : FVector(WallThickness / 2.0, HalfLength, HalfHeight);
			Wall.Color = Wall.Part == EPart::LowWall ? BaseColor : PlasterColor;
			OutParts.Add(Wall);
		}

		// A wall with an opening in the middle, from InOpenBottom to InOpenTop. A width of 0 leaves it closed.
		void AddWallWithOpening(TArray<FHousePart>& OutParts, ESide InSide, double InHalfWidth, double InWidth, double InOpenBottom, double InOpenTop)
		{
			// The side walls fit between the front and the back one.
			const auto bAlongX = InSide == ESide::Front || InSide == ESide::Back;
			const auto End = bAlongX ? InHalfWidth : InHalfWidth - WallThickness;
			if (InWidth <= 0.0)
			{
				AddWall(OutParts, InSide, InHalfWidth, -End, End, 0.0, LowWallHeight);
				AddWall(OutParts, InSide, InHalfWidth, -End, End, LowWallHeight, WallHeight);
				return;
			}

			const auto Open = InWidth / 2.0;
			if (InOpenBottom > LowWallHeight)
			{
				AddWall(OutParts, InSide, InHalfWidth, -End, End, 0.0, LowWallHeight);
				AddWall(OutParts, InSide, InHalfWidth, -Open, Open, LowWallHeight, InOpenBottom);
			}
			else
			{
				AddWall(OutParts, InSide, InHalfWidth, -End, -Open, 0.0, LowWallHeight);
				AddWall(OutParts, InSide, InHalfWidth, Open, End, 0.0, LowWallHeight);
			}
			AddWall(OutParts, InSide, InHalfWidth, -End, -Open, LowWallHeight, WallHeight);
			AddWall(OutParts, InSide, InHalfWidth, Open, End, LowWallHeight, WallHeight);
			AddWall(OutParts, InSide, InHalfWidth, -Open, Open, InOpenTop, WallHeight);
		}

		// InSize is the full size; the piece stands on the floor.
		void AddFurniture(TArray<FHousePart>& OutParts, const FVector2D& InAt, const FVector& InSize, const FLinearColor& InColor, double InBottom = 0.0)
		{
			FHousePart Piece;
			Piece.Part = EPart::Furniture;
			Piece.Centre = FVector(InAt, FloorHeight + InBottom + InSize.Z / 2.0);
			Piece.HalfSize = InSize / 2.0;
			Piece.Color = InColor;
			OutParts.Add(Piece);
		}

		// The ridge runs along X, so the roof slopes down over the door.
		void AddRoof(TArray<FHousePart>& OutParts, double InHalfWidth)
		{
			const auto Pitch = FMath::DegreesToRadians(RoofPitch);
			const auto Eaves = FloorHeight + WallHeight;
			const auto Rise = InHalfWidth * FMath::Tan(Pitch);
			const auto Reach = InHalfWidth + Overhang;
			for (const auto Sign : { 1.0, -1.0 })
			{
				FHousePart Slab;
				Slab.Part = EPart::Roof;
				Slab.Centre = FVector(0.0, Sign * Reach / 2.0, Eaves + Rise - Reach / 2.0 * FMath::Tan(Pitch) + RoofThickness / 2.0 / FMath::Cos(Pitch));
				Slab.HalfSize = FVector(Reach, Reach / 2.0 / FMath::Cos(Pitch), RoofThickness / 2.0);
				// A positive roll turns +Y towards -Z in Unreal's left-handed space.
				Slab.Roll = Sign * RoofPitch;
				Slab.Color = RoofColor;
				OutParts.Add(Slab);
			}
			for (int32 Step = 0; Step < GableSteps; ++Step)
			{
				// Each step reaches the slope with its top corner, so nothing pokes through the roof.
				const auto StepHeight = Rise / GableSteps;
				const auto HalfDepth = InHalfWidth * (1.0 - static_cast<double>(Step + 1) / GableSteps);
				if (HalfDepth <= 0.0) break;
				for (const auto Sign : { 1.0, -1.0 })
				{
					FHousePart Gable;
					Gable.Part = EPart::Roof;
					Gable.Centre = FVector(Sign * (InHalfWidth - WallThickness / 2.0), 0.0, Eaves + (Step + 0.5) * StepHeight);
					Gable.HalfSize = FVector(WallThickness / 2.0, HalfDepth, StepHeight / 2.0);
					Gable.Color = PlasterColor;
					OutParts.Add(Gable);
				}
			}
		}
	}

	FVector GetLightSpot(int32 InTiles, double InTileSize)
	{
		constexpr double Height = 215.0;
		constexpr double TowardsMiddle = 0.6;
		return FVector(GetTableSpot(GetHalfWidth(InTiles, InTileSize) - WallThickness) * (1.0 - TowardsMiddle), FloorHeight + Height);
	}

	double GetHalfWidth(int32 InTiles, double InTileSize)
	{
		constexpr double Gap = 10.0; // To the edge of its tiles.
		return InTiles * InTileSize / 2.0 - Gap;
	}

	TArray<FHousePart> MakeParts(int32 InTiles, double InTileSize)
	{
		const auto Half = GetHalfWidth(InTiles, InTileSize);
		TArray<FHousePart> Parts;

		FHousePart Floor;
		Floor.Centre = FVector(0.0, 0.0, FloorHeight / 2.0);
		Floor.HalfSize = FVector(Half, Half, FloorHeight / 2.0);
		Floor.Color = FloorColor;
		Parts.Add(Floor);

		AddWallWithOpening(Parts, ESide::Front, Half, DoorWidth, 0.0, DoorHeight);
		AddWallWithOpening(Parts, ESide::Back, Half, 0.0, 0.0, 0.0);
		AddWallWithOpening(Parts, ESide::Left, Half, WindowWidth, WindowBottom, WindowTop);
		AddWallWithOpening(Parts, ESide::Right, Half, WindowWidth, WindowBottom, WindowTop);
		AddRoof(Parts, Half);

		// Along the back wall and in the corners, so the middle and the way in stay free.
		const auto In = Half - WallThickness;
		AddFurniture(Parts, FVector2D(In - 55.0, -In + 105.0), FVector(100.0, 200.0, 45.0), WoodColor); // Bed
		AddFurniture(Parts, FVector2D(In - 55.0, -In + 120.0), FVector(90.0, 160.0, 14.0), ClothColor, 45.0);
		AddFurniture(Parts, FVector2D(-In + 50.0, -In + 45.0), FVector(90.0, 80.0, 95.0), IronColor); // Stove
		AddFurniture(Parts, FVector2D(0.0, -In + 25.0), FVector(130.0, 40.0, 180.0), WoodColor); // Cupboard
		const auto Table = GetTableSpot(In);
		AddFurniture(Parts, Table, FVector(80.0, 120.0, TableHeight), WoodColor);
		AddFurniture(Parts, Table - FVector2D(0.0, 90.0), FVector(40.0, 40.0, 45.0), WoodColor);
		AddFurniture(Parts, Table + FVector2D(0.0, 90.0), FVector(40.0, 40.0, 45.0), WoodColor);

		// The lamp on it: a foot, the glass and a lid.
		constexpr double FootHeight = 5.0;
		constexpr double GlassHeight = 20.0;
		AddFurniture(Parts, Table, FVector(18.0, 18.0, FootHeight), IronColor, TableHeight);
		AddFurniture(Parts, Table, FVector(13.0, 13.0, GlassHeight), GlassColor, TableHeight + FootHeight);
		Parts.Last().Part = EPart::Lamp;
		AddFurniture(Parts, Table, FVector(18.0, 18.0, 4.0), IronColor, TableHeight + FootHeight + GlassHeight);
		return Parts;
	}

	bool IsInside(const FVector& InFarmer, double InHalfWidth, bool bInWasInside)
	{
		const auto Reach = InHalfWidth + (bInWasInside ? LeaveMargin : 0.0);
		return FMath::Abs(InFarmer.X) < Reach && FMath::Abs(InFarmer.Y) < Reach;
	}

	bool MakesWay(EPart InPart, ESide InSide, const FVector& InCamera, double InHalfWidth)
	{
		if (InPart == EPart::Roof)
		{
			// Only a camera in the room, under the eaves, sees the roof from below.
			const auto bInRoom = FMath::Max(FMath::Abs(InCamera.X), FMath::Abs(InCamera.Y)) < InHalfWidth;
			return !bInRoom || InCamera.Z > FloorHeight + WallHeight;
		}
		if (InPart != EPart::HighWall) return false;

		// The wall's inner face, so the lens never sits inside a wall.
		const auto Face = InHalfWidth - WallThickness;
		switch (InSide)
		{
			case ESide::Front: return InCamera.Y > Face;
			case ESide::Back: return InCamera.Y < -Face;
			case ESide::Left: return InCamera.X < -Face;
			default: return InCamera.X > Face;
		}
	}
}
