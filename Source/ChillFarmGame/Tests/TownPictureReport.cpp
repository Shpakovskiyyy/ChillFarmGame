// Top-down pictures of the town the layout rule makes on the game's own 2048 maps, to be looked at. Run
// ChillFarmGame.Reports.TownPictures, then open Saved/Reports/Town_Seed*.png. It also checks on those maps
// that every door can be walked to from the farm.
//
// Colours: the farm road is brown, streets sandy, the square pale, the green bright; buildings are roofs with
// a dark door on the side they face; gardens are striped, fences dark lines, the farm's plot is hatched.
// Ground gets lighter with every level; slopes are shaded.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "TownTestMaps.h"
#include "TileReachability.h"
#include "TownLayout.h"
#include "TownSite.h"

#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace TownPicturePrivate
{
	constexpr int32 Pixel = 8;
	constexpr int32 Margin = 8;
	constexpr int32 PlotMargin = 4;

	struct FCanvas
	{
		FIntPoint Origin = FIntPoint::ZeroValue;
		int32 Tiles = 0;
		int32 Width = 0;
		TArray<FColor> Pixels;

		FCanvas(const FIntPoint& InOrigin, int32 InTiles)
			: Origin(InOrigin)
			, Tiles(InTiles)
			, Width(InTiles * Pixel)
		{
			Pixels.Init(FColor::Black, Width * Width);
		}

		// A rectangle in pixels from a tile's north-west corner, clipped.
		void Rect(const FIntPoint& InTile, int32 InX, int32 InY, int32 InW, int32 InH, const FColor& InColor)
		{
			const auto At = (InTile - Origin) * Pixel + FIntPoint(InX, InY);
			for (int32 Y = FMath::Max(At.Y, 0); Y < FMath::Min(At.Y + InH, Width); ++Y)
			{
				for (int32 X = FMath::Max(At.X, 0); X < FMath::Min(At.X + InW, Width); ++X) Pixels[X + Y * Width] = InColor;
			}
		}

		void Tile(const FIntPoint& InTile, const FColor& InColor) { Rect(InTile, 0, 0, Pixel, Pixel, InColor); }
	};

	FColor Shade(const FColor& InColor, float InBy)
	{
		const auto Scale = [InBy](uint8 InValue) { return static_cast<uint8>(FMath::Clamp(InValue * InBy, 0.f, 255.f)); };
		return FColor(Scale(InColor.R), Scale(InColor.G), Scale(InColor.B));
	}

	FColor GroundColor(const FTileData& InData, int32 InLevel)
	{
		if (InData.IsWater()) return FColor(78, 140, 190);
		auto Color = FColor(128, 160, 82);
		if (InData.Type == ETileType::Dirt) Color = FColor(150, 128, 90);
		if (InData.Type == ETileType::Sand) Color = FColor(208, 190, 135);
		if (InData.Type == ETileType::Rock) Color = FColor(140, 138, 132);
		if (InData.Type == ETileType::Road) Color = FColor(166, 126, 84);
		Color = Shade(Color, 1.f + 0.07f * (static_cast<int32>(InData.Height) - InLevel));
		return InData.IsSlope() ? Shade(Color, 0.86f) : Color;
	}

	FColor RoofColor(const FTownBuilding& InBuilding)
	{
		switch (InBuilding.Kind)
		{
			case ETownBuildingKind::GeneralStore: return FColor(52, 110, 168);
			case ETownBuildingKind::Smithy: return FColor(82, 80, 92);
			case ETownBuildingKind::SeedStall: return FColor(196, 62, 52);
			case ETownBuildingKind::MarketStall: return FColor(226, 140, 52);
			case ETownBuildingKind::FeedStore: return FColor(184, 148, 60);
			case ETownBuildingKind::Inn: return FColor(128, 58, 122);
			case ETownBuildingKind::Bakery: return FColor(214, 156, 96);
			case ETownBuildingKind::TownHall: return FColor(44, 72, 112);
			case ETownBuildingKind::Chapel: return FColor(236, 230, 214);
			case ETownBuildingKind::Carpenter: return FColor(128, 92, 58);
			case ETownBuildingKind::Weaver: return FColor(96, 144, 140);
			case ETownBuildingKind::Clinic: return FColor(120, 176, 168);
			case ETownBuildingKind::Barn: return FColor(132, 52, 40);
			case ETownBuildingKind::Henhouse: return FColor(170, 116, 74);
			default: return FColor(176, 80, 54);
		}
	}

	void DrawBuilding(FCanvas& Canvas, const FTownBuilding& InBuilding)
	{
		const auto NW = InBuilding.NW;
		const int32 W = InBuilding.Size.X * Pixel;
		const int32 H = InBuilding.Size.Y * Pixel;
		if (InBuilding.Kind == ETownBuildingKind::Well)
		{
			Canvas.Rect(NW, -2, -2, W + 4, H + 4, FColor(70, 70, 74));
			Canvas.Rect(NW, 1, 1, W - 2, H - 2, FColor(96, 176, 214));
			return;
		}
		if (InBuilding.Kind == ETownBuildingKind::Noticeboard)
		{
			Canvas.Rect(NW, 1, 2, W - 2, H - 4, FColor(78, 52, 28));
			Canvas.Rect(NW, 2, 3, W - 4, H - 6, FColor(238, 226, 190));
			return;
		}

		// A shadow down and to the right, the roof, and its ridge along the longer side.
		const auto Roof = RoofColor(InBuilding);
		Canvas.Rect(NW, 4, 4, W, H, FColor(52, 56, 44));
		Canvas.Rect(NW, 0, 0, W, H, Shade(Roof, 0.6f));
		Canvas.Rect(NW, 1, 1, W - 2, H - 2, Roof);
		const auto bSide = InBuilding.Facing == ETileDirection::East || InBuilding.Facing == ETileDirection::West;
		if (bSide) Canvas.Rect(NW, W / 2, 1, W / 2 - 1, H - 2, Shade(Roof, 0.82f));
		else Canvas.Rect(NW, 1, H / 2, W - 2, H / 2 - 1, Shade(Roof, 0.82f));

		const auto Door = InBuilding.Door - TileData::GetDirectionOffset(InBuilding.Facing);
		const auto Step = TileData::GetDirectionOffset(InBuilding.Facing);
		const auto Dark = FColor(40, 28, 18);
		if (Step.X != 0) Canvas.Rect(Door, Step.X > 0 ? Pixel - 3 : 0, 1, 3, Pixel - 2, Dark);
		else Canvas.Rect(Door, 1, Step.Y > 0 ? Pixel - 3 : 0, Pixel - 2, 3, Dark);
	}

	void Draw(const FString& InPath, const FTileGrid& InGrid, const FTownPlan& InPlan, const TSet<FIntPoint>& InKept,
		int32 InRadius)
	{
		const int32 Half = InRadius + Margin;
		FCanvas Canvas(InPlan.Centre - FIntPoint(Half, Half), 2 * Half + 1);
		const int32 Level = InGrid.GetTile(InPlan.Centre).Height;
		for (int32 V = 0; V < Canvas.Tiles; ++V)
		{
			for (int32 U = 0; U < Canvas.Tiles; ++U)
			{
				const auto Tile = Canvas.Origin + FIntPoint(U, V);
				const auto* Data = InGrid.FindTile(Tile);
				if (!Data) continue;
				Canvas.Tile(Tile, GroundColor(*Data, Level));
				// A cliff: a dark edge where the next tile is lower.
				const auto* East = InGrid.FindTile(Tile + FIntPoint(1, 0));
				const auto* South = InGrid.FindTile(Tile + FIntPoint(0, 1));
				if (East && !Data->IsSlope() && !East->IsSlope() && East->Height != Data->Height)
				{
					Canvas.Rect(Tile, Pixel - 2, 0, 2, Pixel, FColor(72, 68, 50));
				}
				if (South && !Data->IsSlope() && !South->IsSlope() && South->Height != Data->Height)
				{
					Canvas.Rect(Tile, 0, Pixel - 2, Pixel, 2, FColor(72, 68, 50));
				}
				if (InKept.Contains(Tile) && (U + V) % 3 == 0) Canvas.Rect(Tile, 2, 2, 4, 4, FColor(240, 236, 200));
			}
		}
		for (const auto& Tile : InPlan.StreetTiles) Canvas.Tile(Tile, FColor(204, 176, 128));
		for (const auto& Tile : InPlan.SquareTiles)
		{
			Canvas.Tile(Tile, (Tile.X + Tile.Y) % 2 == 0 ? FColor(212, 196, 164) : FColor(204, 188, 156));
		}
		for (const auto& Tile : InPlan.PathTiles) Canvas.Rect(Tile, 2, 2, Pixel - 4, Pixel - 4, FColor(204, 176, 128));
		for (const auto& Tile : InPlan.GreenTiles) Canvas.Tile(Tile, FColor(150, 192, 92));
		for (const auto& Tile : InPlan.GardenTiles)
		{
			Canvas.Tile(Tile, FColor(116, 134, 62));
			for (int32 Row = 1; Row < Pixel; Row += 3) Canvas.Rect(Tile, 0, Row, Pixel, 1, FColor(150, 118, 74));
		}
		const TSet<FIntPoint> Fences(InPlan.FenceTiles);
		for (const auto& Tile : InPlan.FenceTiles)
		{
			const auto Rail = FColor(92, 62, 34);
			Canvas.Rect(Tile, 2, 2, 4, 4, Rail);
			if (Fences.Contains(Tile + FIntPoint(1, 0))) Canvas.Rect(Tile, 4, 3, Pixel, 2, Rail);
			if (Fences.Contains(Tile + FIntPoint(0, 1))) Canvas.Rect(Tile, 3, 4, 2, Pixel, Rail);
		}
		// The green's tree.
		if (InPlan.Green != FIntPoint::NoneValue)
		{
			Canvas.Rect(InPlan.Green, -6, -4, 20, 16, FColor(70, 112, 46));
			Canvas.Rect(InPlan.Green, -2, -8, 12, 24, FColor(70, 112, 46));
			Canvas.Rect(InPlan.Green, -2, -4, 10, 10, FColor(92, 138, 56));
		}
		for (const auto& Building : InPlan.Buildings) DrawBuilding(Canvas, Building);
		FImageUtils::SaveImageByExtension(*InPath, FImageView(Canvas.Pixels.GetData(), Canvas.Width, Canvas.Width));
	}

	// Doors that cannot be walked to from the farm with the town's buildings and fences standing.
	int32 CountLostDoors(const FTileGrid& InGrid, const FTownPlan& InPlan, const FIntPoint& InFarm, int32 InReach)
	{
		TSet<FIntPoint> Blocked(InPlan.FenceTiles);
		for (const auto& Building : InPlan.Buildings)
		{
			for (int32 Y = Building.NW.Y; Y <= Building.GetMax().Y; ++Y)
			{
				for (int32 X = Building.NW.X; X <= Building.GetMax().X; ++X) Blocked.Add(FIntPoint(X, Y));
			}
		}
		TSet<FIntPoint> Seen = { InFarm };
		TArray<FIntPoint> Queue = { InFarm };
		for (int32 Head = 0; Head < Queue.Num(); ++Head)
		{
			const auto Tile = Queue[Head];
			for (const auto& Offset : FTileGrid::GetCardinalOffsets())
			{
				const auto Next = Tile + Offset;
				if (FMath::Abs(Next.X - InFarm.X) > InReach || FMath::Abs(Next.Y - InFarm.Y) > InReach) continue;
				const auto* Data = InGrid.FindTile(Next);
				if (!Data || Seen.Contains(Next) || Blocked.Contains(Next)) continue;
				if (!TileReachability::CanStep(InGrid.GetTile(Tile), *Data, Offset)) continue;
				Seen.Add(Next);
				Queue.Add(Next);
			}
		}
		int32 Lost = 0;
		for (const auto& Building : InPlan.Buildings) Lost += Seen.Contains(Building.Door) ? 0 : 1;
		return Lost;
	}
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownPictureReport, "ChillFarmGame.Reports.TownPictures", TileTestUtils::SpecFlags)

bool FTownPictureReport::RunTest(const FString& Parameters)
{
	using namespace TownPicturePrivate;
	constexpr int32 Seeds[] = { 1, 2, 3, 4, 5, 6, 7, 8 };
	const auto Directory = FPaths::ProjectSavedDir() / TEXT("Reports");
	IFileManager::Get().MakeDirectory(*Directory, true);
	FString Report;
	const auto Line = [this, &Report](const FString& InText)
	{
		Report += InText + LINE_TERMINATOR;
		AddInfo(InText);
	};

	for (const int32 Seed : Seeds)
	{
		TownTestMaps::FTownMap Map;
		// Before any village: only the farm's road is added below.
		if (!TestTrue(TEXT("Generated"), TownTestMaps::Generate(Seed, Map, false))) return false;
		auto& Grid = *Map.Grid;
		auto& Context = *Map.Context;
		const auto Home = Context.FindHomePlot();
		if (!TestTrue(TEXT("A farm"), Home.IsSet())) return false;

		FTownInput Input;
		Input.Farm = Home->GetCenter();
		Input.Seed = Seed;
		// What the villages keep off today (the good farm sites and the farm), and a margin round the farm.
		Input.Kept.Append(Context.GetReservedTiles());
		for (int32 Y = Home->Min.Y - PlotMargin; Y <= Home->GetMax().Y + PlotMargin; ++Y)
		{
			for (int32 X = Home->Min.X - PlotMargin; X <= Home->GetMax().X + PlotMargin; ++X) Input.Kept.Add(FIntPoint(X, Y));
		}

		const FTownSiteSettings SiteSettings;
		const FTownSettings Settings;
		auto Start = FPlatformTime::Seconds();
		Input.Centre = TownSite::Pick(Grid, Input, SiteSettings);
		const double SiteMs = (FPlatformTime::Seconds() - Start) * 1000.0;
		if (!TestTrue(TEXT("A place for the town"), Input.Centre != FIntPoint::NoneValue)) continue;

		Start = FPlatformTime::Seconds();
		const auto Plan = TownLayout::Build(Grid, Input, Settings);
		const double LayoutMs = (FPlatformTime::Seconds() - Start) * 1000.0;
		if (!TestFalse(TEXT("A town"), Plan.IsEmpty())) continue;

		TSet<int32> Levels;
		for (const auto& Building : Plan.Buildings) Levels.Add(Grid.GetTile(Building.NW).Height);
		const int32 Reach = SiteSettings.Far + Settings.Radius + Margin;
		const int32 Lost = CountLostDoors(Grid, Plan, Input.Farm, Reach);
		TileTestUtils::TestEq(*this, *FString::Printf(TEXT("Seed %d doors that cannot be walked to from the farm"), Seed), Lost, 0);
		Line(FString::Printf(TEXT("seed %d: square (%d, %d), %d tiles from the farm, %d of %d buildings, %d streets, ")
			TEXT("%d levels built on, green %s, %d garden and %d fence tiles, %d doors lost, site %.0f ms, layout %.0f ms"),
			Seed, Plan.Centre.X, Plan.Centre.Y, FMath::RoundToInt32(double((Plan.Centre - Input.Farm).Size())), Plan.CountBuildings(),
			Settings.BuildingCount, Plan.Streets.Num(), Levels.Num(), Plan.Green != FIntPoint::NoneValue ? TEXT("yes") : TEXT("no"),
			Plan.GardenTiles.Num(), Plan.FenceTiles.Num(), Lost, SiteMs, LayoutMs));

		const int32 Streetless = TownTestMaps::CountStreetless(Grid, Plan);
		TileTestUtils::TestEq(*this, *FString::Printf(TEXT("Seed %d buildings with no street in front"), Seed), Streetless, 0);
		Line(FString::Printf(TEXT("seed %d: %d buildings with no street in front"), Seed, Streetless));

		// The smallest and largest town asked for, on the same map and site.
		for (const int32 Count : { 40, 60 })
		{
			FTownSettings Sized;
			Sized.BuildingCount = Count;
			const auto Other = TownLayout::Build(Grid, Input, Sized);
			const int32 OtherLost = CountLostDoors(Grid, Other, Input.Farm, Reach);
			const int32 OtherStreetless = TownTestMaps::CountStreetless(Grid, Other);
			TileTestUtils::TestEq(*this, *FString::Printf(TEXT("Seed %d, %d asked: doors lost"), Seed, Count), OtherLost, 0);
			TileTestUtils::TestEq(*this, *FString::Printf(TEXT("Seed %d, %d asked: no street"), Seed, Count), OtherStreetless, 0);
			Line(FString::Printf(TEXT("seed %d: asked %d, built %d, %d doors lost, %d with no street"),
				Seed, Count, Other.CountBuildings(), OtherLost, OtherStreetless));
		}

		TMap<int32, int32> Houses;
		for (const auto& Building : Plan.Buildings)
		{
			if (Building.Kind == ETownBuildingKind::House) ++Houses.FindOrAdd(Building.Size.X);
		}
		Line(FString::Printf(TEXT("seed %d: houses of 6, 7 and 8 tiles: %d, %d, %d"), Seed, Houses.FindRef(6), Houses.FindRef(7),
			Houses.FindRef(8)));

		// The farm road as wiring would lay it: to the main street's end instead of the village's middle.
		Context.Villages = { Plan.Entry };
		NewObject<UVillageRoadPass>()->Execute(Context);
		const auto CountRoad = [&Grid](const TArray<FIntPoint>& InTiles)
		{
			int32 Count = 0;
			for (const auto& Tile : InTiles) Count += Grid.GetTile(Tile).Type == ETileType::Road ? 1 : 0;
			return Count;
		};
		TArray<FIntPoint> Walls;
		for (const auto& Building : Plan.Buildings)
		{
			for (int32 Y = Building.NW.Y; Y <= Building.GetMax().Y; ++Y)
			{
				for (int32 X = Building.NW.X; X <= Building.GetMax().X; ++X) Walls.Add(FIntPoint(X, Y));
			}
		}
		Line(FString::Printf(TEXT("seed %d: farm road tiles on buildings %d, gardens %d, fences %d, green %d, square %d"),
			Seed, CountRoad(Walls), CountRoad(Plan.GardenTiles), CountRoad(Plan.FenceTiles), CountRoad(Plan.GreenTiles),
			CountRoad(Plan.SquareTiles)));
		Draw(Directory / FString::Printf(TEXT("Town_Seed%d.png"), Seed), Grid, Plan, Input.Kept, Settings.Radius);
	}

	FFileHelper::SaveStringToFile(Report, *(Directory / TEXT("TownPictures.txt")));
	return true;
}


// The same maps as a new game gets them, town included.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownInWorldReport, "ChillFarmGame.Reports.TownInWorld", TileTestUtils::SpecFlags)

bool FTownInWorldReport::RunTest(const FString& Parameters)
{
	using namespace TownPicturePrivate;
	const auto Directory = FPaths::ProjectSavedDir() / TEXT("Reports");
	IFileManager::Get().MakeDirectory(*Directory, true);
	for (int32 Seed = 1; Seed <= 8; ++Seed)
	{
		TownTestMaps::FTownMap Map;
		if (!TestTrue(TEXT("Generated"), TownTestMaps::Generate(Seed, Map, true))) return false;
		const auto& Grid = *Map.Grid;
		const auto& Context = *Map.Context;
		const auto& Town = Context.Town;
		const auto Home = Context.FindHomePlot();
		if (!TestTrue(TEXT("A farm"), Home.IsSet()) || !TestFalse(TEXT("A town"), Town.IsEmpty())) continue;

		const auto IsRoad = [&Grid](const FIntPoint& InTile) { return Grid.Contains(InTile) && Grid.GetTile(InTile).Type == ETileType::Road; };
		// Along roads alone from beside the farm's plot.
		TSet<FIntPoint> Joined;
		TArray<FIntPoint> Queue;
		for (int32 Y = Home->Min.Y - 1; Y <= Home->GetMax().Y + 1; ++Y)
		{
			for (int32 X = Home->Min.X - 1; X <= Home->GetMax().X + 1; ++X)
			{
				if (!IsRoad(FIntPoint(X, Y))) continue;
				Joined.Add(FIntPoint(X, Y));
				Queue.Add(FIntPoint(X, Y));
			}
		}
		for (int32 Head = 0; Head < Queue.Num(); ++Head)
		{
			for (const auto& Offset : FTileGrid::GetCardinalOffsets())
			{
				const auto Tile = Queue[Head];
				const auto Next = Tile + Offset;
				if (!IsRoad(Next) || Joined.Contains(Next) || !TileReachability::CanStep(Grid.GetTile(Tile), Grid.GetTile(Next), Offset)) continue;
				Joined.Add(Next);
				Queue.Add(Next);
			}
		}

		TArray<FIntPoint> Closed = Town.FenceTiles;
		Closed.Append(Town.GardenTiles);
		for (const auto& Building : Town.Buildings)
		{
			// These stand on the square, where an old road may have been: the ground there is paved anyway.
			const auto bOnSquare = Building.Kind == ETownBuildingKind::Well || Building.Kind == ETownBuildingKind::Noticeboard
				|| Building.Kind == ETownBuildingKind::SeedStall || Building.Kind == ETownBuildingKind::MarketStall;
			if (bOnSquare) continue;
			for (int32 Y = Building.NW.Y; Y <= Building.GetMax().Y; ++Y)
			{
				for (int32 X = Building.NW.X; X <= Building.GetMax().X; ++X) Closed.Add(FIntPoint(X, Y));
			}
		}
		int32 Crossed = 0;
		for (const auto& Tile : Closed)
		{
			if (!IsRoad(Tile)) continue;
			++Crossed;
			AddInfo(FString::Printf(TEXT("seed %d: a road crosses the town at (%d, %d)"), Seed, Tile.X, Tile.Y));
		}
		int32 Villages = 0;
		int32 Nearest = MAX_int32;
		for (const auto& Village : Context.Villages)
		{
			auto bJoined = false;
			for (const auto& Offset : FTileGrid::GetCardinalOffsets()) bJoined |= Joined.Contains(Village + Offset);
			Villages += bJoined ? 1 : 0;
			Nearest = FMath::Min(Nearest, FMath::RoundToInt32(double((Village - Town.Centre).Size())));
		}
		constexpr int32 Reach = 280;
		const int32 Lost = CountLostDoors(Grid, Town, Home->GetCenter(), Reach);
		TestTrue(*FString::Printf(TEXT("Seed %d: a road from the farm to the main street"), Seed), Joined.Contains(Town.Entry));
		TileTestUtils::TestEq(*this, *FString::Printf(TEXT("Seed %d: road tiles on buildings, gardens and fences"), Seed), Crossed, 0);
		TileTestUtils::TestEq(*this, *FString::Printf(TEXT("Seed %d: doors lost"), Seed), Lost, 0);
		AddInfo(FString::Printf(TEXT("seed %d: town of %d at (%d, %d), %d tiles from the farm; %d of %d other villages joined, the nearest %d tiles from the town"),
			Seed, Town.CountBuildings(), Town.Centre.X, Town.Centre.Y, FMath::RoundToInt32(double((Town.Centre - Home->GetCenter()).Size())),
			Villages, Context.Villages.Num(), Nearest));
		TSet<FIntPoint> Kept;
		Kept.Append(Context.GetReservedTiles());
		Draw(Directory / FString::Printf(TEXT("TownWorld_Seed%d.png"), Seed), Grid, Town, Kept, FTownSettings().Radius);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
