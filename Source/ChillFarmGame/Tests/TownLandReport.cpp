// How much room there is for a town near the farm on the game's own 2048 maps with regions on. Not a check
// but a measurement: run ChillFarmGame.Reports.TownLand, then read Saved/Reports/TownLand.txt and the
// TownLand_Seed*.png pictures beside it.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "TownSite.h"
#include "TownTestMaps.h"
#include "RegionRules.h"
#include "TileReachability.h"
#include "TileVillageSites.h"

#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace TownLandReportPrivate
{
	// A building with its share of yard and lane, as the site rule counts it: a 6 x 6 house with its gaps.
	constexpr int32 LotSide = TownSite::LotSide;
	constexpr int32 CentreStep = 4;
	constexpr int32 MaxLevelling = 2;
	constexpr int32 WalkSlack = 8;
	constexpr int32 PlotMargin = 4;
	constexpr int32 LotGoal = 48;
	constexpr int32 Radii[] = { 48, 64 };
	constexpr uint8 NoLot = MAX_uint8;

	enum class ERule : uint8 { OneHeight, OwnHeight, Levelled, Num };

	struct FLand
	{
		FIntPoint Size = FIntPoint::ZeroValue;
		// Per lot by its north-west tile: the lowest and highest tile, NoLot in Low when it takes water or a kept tile.
		TArray<uint8> Low, High;
		// The level of a lot that needs no work: flat, buildable and one height. NoLot otherwise.
		TArray<uint8> Flat;
	};

	struct FCount
	{
		int32 Lots[static_cast<int32>(ERule::Num)] = {};
		int32 SameLevelArea = 0;
	};

	bool IsBuildType(const FTileData& InTile)
	{
		return InTile.Type == ETileType::Grass || InTile.Type == ETileType::Dirt || InTile.Type == ETileType::Sand;
	}

	FLand Survey(const FTileGrid& InGrid, const TArray<bool>& InKept)
	{
		FLand Land;
		Land.Size = InGrid.GetSize();
		const int32 Total = Land.Size.X * Land.Size.Y;
		Land.Low.Init(NoLot, Total);
		Land.High.Init(0, Total);
		Land.Flat.Init(NoLot, Total);
		const auto Tiles = InGrid.GetTiles();
		for (int32 Y = 0; Y + LotSide <= Land.Size.Y; ++Y)
		{
			for (int32 X = 0; X + LotSide <= Land.Size.X; ++X)
			{
				uint8 Low = NoLot, High = 0;
				auto bBare = true;
				auto bUsable = true;
				for (int32 V = 0; V < LotSide && bUsable; ++V)
				{
					for (int32 U = 0; U < LotSide; ++U)
					{
						const int32 Index = X + U + (Y + V) * Land.Size.X;
						const auto& Tile = Tiles[Index];
						if (Tile.IsWater() || InKept[Index])
						{
							bUsable = false;
							break;
						}
						Low = FMath::Min(Low, Tile.Height);
						High = FMath::Max(High, Tile.Height);
						bBare &= IsBuildType(Tile) && !Tile.IsSlope();
					}
				}
				if (!bUsable) continue;

				const int32 Index = X + Y * Land.Size.X;
				Land.Low[Index] = Low;
				Land.High[Index] = High;
				if (bBare && Low == High) Land.Flat[Index] = Low;
			}
		}
		return Land;
	}

	// Which tiles within InRadius (a square around the centre) can be walked to from the centre. With InSameLevel
	// only over buildable tiles on the centre's level.
	void Walk(const FTileGrid& InGrid, const FIntPoint& InCentre, int32 InRadius, bool bSameLevel, TArray<bool>& OutSeen,
		TArray<FIntPoint>& Queue)
	{
		const int32 Side = 2 * InRadius + 1;
		OutSeen.Init(false, Side * Side);
		Queue.Reset();
		const auto Origin = InCentre - FIntPoint(InRadius, InRadius);
		const auto Level = InGrid.GetTile(InCentre).Height;
		OutSeen[InRadius + InRadius * Side] = true;
		Queue.Add(InCentre);
		for (int32 Head = 0; Head < Queue.Num(); ++Head)
		{
			const auto Tile = Queue[Head];
			for (const auto& Offset : FTileGrid::GetCardinalOffsets())
			{
				const auto Next = Tile + Offset;
				const auto Local = Next - Origin;
				if (Local.X < 0 || Local.Y < 0 || Local.X >= Side || Local.Y >= Side || !InGrid.Contains(Next)) continue;
				const int32 LocalIndex = Local.X + Local.Y * Side;
				if (OutSeen[LocalIndex]) continue;
				const auto& Data = InGrid.GetTile(Next);
				if (bSameLevel && (Data.Height != Level || Data.IsSlope() || !IsBuildType(Data))) continue;
				if (!bSameLevel && !TileReachability::CanStep(InGrid.GetTile(Tile), Data, Offset)) continue;
				OutSeen[LocalIndex] = true;
				Queue.Add(Next);
			}
		}
	}

	// Lots that fit side by side in the disk, taken greedily row by row.
	int32 Pack(const FLand& InLand, const FIntPoint& InCentre, int32 InRadius, int32 InLevel, ERule InRule,
		const TArray<bool>& InSeen, int32 InSeenRadius, TArray<bool>& Used)
	{
		const int32 Side = 2 * InRadius + 1;
		const int32 SeenSide = 2 * InSeenRadius + 1;
		Used.Init(false, Side * Side);
		int32 Count = 0;
		for (int32 V = 0; V + LotSide <= Side; ++V)
		{
			for (int32 U = 0; U + LotSide <= Side; ++U)
			{
				const int32 Far = LotSide - 1;
				const int32 DX = FMath::Max(FMath::Abs(U - InRadius), FMath::Abs(U + Far - InRadius));
				const int32 DY = FMath::Max(FMath::Abs(V - InRadius), FMath::Abs(V + Far - InRadius));
				if (DX * DX + DY * DY > InRadius * InRadius) continue;
				if (Used[U + V * Side] || Used[U + Far + V * Side] || Used[U + (V + Far) * Side]
					|| Used[U + Far + (V + Far) * Side]) continue;

				const auto Tile = InCentre - FIntPoint(InRadius, InRadius) + FIntPoint(U, V);
				if (Tile.X < 0 || Tile.Y < 0 || Tile.X >= InLand.Size.X || Tile.Y >= InLand.Size.Y) continue;
				const int32 Index = Tile.X + Tile.Y * InLand.Size.X;
				if (InRule == ERule::Levelled)
				{
					if (InLand.Low[Index] == NoLot || InLevel - InLand.Low[Index] > MaxLevelling
						|| InLand.High[Index] - InLevel > MaxLevelling) continue;
				}
				else
				{
					if (InLand.Flat[Index] == NoLot) continue;
					if (InRule == ERule::OneHeight && InLand.Flat[Index] != InLevel) continue;
					const auto Local = Tile - InCentre + FIntPoint(InSeenRadius, InSeenRadius);
					if (!InSeen[Local.X + Local.Y * SeenSide]) continue;
				}
				for (int32 Y = 0; Y < LotSide; ++Y)
				{
					for (int32 X = 0; X < LotSide; ++X) Used[U + X + (V + Y) * Side] = true;
				}
				++Count;
			}
		}
		return Count;
	}

	struct FScratch
	{
		TArray<bool> Level, Any, Used;
		TArray<FIntPoint> Queue;
	};

	FCount Measure(const FTileGrid& InGrid, const FLand& InLand, const FIntPoint& InCentre, int32 InRadius, FScratch& Scratch)
	{
		const int32 WalkRadius = InRadius + WalkSlack;
		Walk(InGrid, InCentre, WalkRadius, true, Scratch.Level, Scratch.Queue);
		FCount Count;
		for (const auto& Tile : Scratch.Queue)
		{
			if ((Tile - InCentre).SizeSquared() <= InRadius * InRadius) ++Count.SameLevelArea;
		}
		Walk(InGrid, InCentre, WalkRadius, false, Scratch.Any, Scratch.Queue);
		const int32 Level = InGrid.GetTile(InCentre).Height;
		for (int32 Rule = 0; Rule < static_cast<int32>(ERule::Num); ++Rule)
		{
			const auto& Seen = static_cast<ERule>(Rule) == ERule::OneHeight ? Scratch.Level : Scratch.Any;
			Count.Lots[Rule] = Pack(InLand, InCentre, InRadius, Level, static_cast<ERule>(Rule), Seen, WalkRadius, Scratch.Used);
		}
		return Count;
	}

	// What the ground is like within InRadius of a centre, and what levelling it to its median height would move.
	FString Describe(const FTileGrid& InGrid, const TArray<bool>& InKept, const FIntPoint& InCentre, int32 InRadius)
	{
		TArray<int32> Heights;
		int32 Total = 0, Water = 0, Slopes = 0, Rock = 0, Kept = 0, Road = 0;
		for (int32 Y = -InRadius; Y <= InRadius; ++Y)
		{
			for (int32 X = -InRadius; X <= InRadius; ++X)
			{
				if (X * X + Y * Y > InRadius * InRadius) continue;
				const auto Tile = InCentre + FIntPoint(X, Y);
				if (!InGrid.Contains(Tile)) continue;
				const auto& Data = InGrid.GetTile(Tile);
				++Total;
				if (InKept[InGrid.GetLayout().ToIndex(Tile)]) ++Kept;
				if (Data.IsWater())
				{
					++Water;
					continue;
				}
				if (Data.IsSlope()) ++Slopes;
				if (Data.Type == ETileType::Rock) ++Rock;
				if (Data.Type == ETileType::Road) ++Road;
				Heights.Add(Data.Height);
			}
		}
		if (Heights.IsEmpty()) return TEXT("no land");

		Heights.Sort();
		const int32 Median = Heights[Heights.Num() / 2];
		int32 At = 0, Off1 = 0, Off2 = 0, More = 0, MaxDelta = 0;
		for (const int32 Height : Heights)
		{
			const int32 Delta = FMath::Abs(Height - Median);
			MaxDelta = FMath::Max(MaxDelta, Delta);
			if (Delta == 0) ++At;
			else if (Delta == 1) ++Off1;
			else if (Delta == 2) ++Off2;
			else ++More;
		}
		const auto Percent = [Total](int32 InCount) { return 100.f * InCount / FMath::Max(Total, 1); };
		return FString::Printf(TEXT("median level %d (%d..%d): at it %.0f%%, 1 off %.0f%%, 2 off %.0f%%, more %.0f%%, max %d; ")
			TEXT("water %.0f%%, slope %.0f%%, rock %.0f%%, road %.0f%%, kept %.0f%%"),
			Median, Heights[0], Heights.Last(), Percent(At), Percent(Off1), Percent(Off2), Percent(More), MaxDelta,
			Percent(Water), Percent(Slopes), Percent(Rock), Percent(Road), Percent(Kept));
	}

	void Keep(TArray<bool>& OutKept, const FTileGrid& InGrid, const FTileFarmSite& InSite, int32 InMargin)
	{
		for (int32 Y = InSite.Min.Y - InMargin; Y <= InSite.GetMax().Y + InMargin; ++Y)
		{
			for (int32 X = InSite.Min.X - InMargin; X <= InSite.GetMax().X + InMargin; ++X)
			{
				if (InGrid.Contains(FIntPoint(X, Y))) OutKept[InGrid.GetLayout().ToIndex(FIntPoint(X, Y))] = true;
			}
		}
	}

	struct FBest
	{
		FIntPoint Centre = FIntPoint::NoneValue;
		int32 Lots = -1;
		FCount Count;
	};

	void WritePicture(const FString& InPath, const FTileGrid& InGrid, const TArray<bool>& InKept, const FIntPoint& InFarm,
		TConstArrayView<TPair<FIntPoint, FColor>> InMarks)
	{
		constexpr int32 Side = 420;
		constexpr int32 Scale = 2;
		constexpr int32 MarkRadius = 3;
		TArray<FColor> Pixels;
		Pixels.Init(FColor::Black, Side * Side * Scale * Scale);
		const auto Put = [&Pixels](int32 U, int32 V, const FColor& InColor)
		{
			if (U < 0 || V < 0 || U >= Side || V >= Side) return;
			for (int32 Y = 0; Y < Scale; ++Y)
			{
				for (int32 X = 0; X < Scale; ++X) Pixels[U * Scale + X + (V * Scale + Y) * Side * Scale] = InColor;
			}
		};
		const auto Origin = InFarm - FIntPoint(Side / 2, Side / 2);
		for (int32 V = 0; V < Side; ++V)
		{
			for (int32 U = 0; U < Side; ++U)
			{
				const auto Tile = Origin + FIntPoint(U, V);
				if (!InGrid.Contains(Tile)) continue;
				const auto& Data = InGrid.GetTile(Tile);
				auto Color = FLinearColor(0.16f, 0.32f, 0.07f);
				if (Data.Type == ETileType::Dirt) Color = FLinearColor(0.25f, 0.16f, 0.07f);
				if (Data.Type == ETileType::Sand) Color = FLinearColor(0.55f, 0.45f, 0.22f);
				if (Data.Type == ETileType::Rock) Color = FLinearColor(0.2f, 0.2f, 0.2f);
				// Lighter with height, so terraces read as steps.
				Color *= 0.55f + 0.16f * Data.Height;
				if (Data.IsSlope()) Color *= 0.7f;
				if (Data.Type == ETileType::Road) Color = FLinearColor(0.75f, 0.6f, 0.4f);
				if (Data.IsWater()) Color = FLinearColor(0.02f, 0.2f, 0.55f);
				if (InKept[InGrid.GetLayout().ToIndex(Tile)] && (U + V) % 6 == 0) Color = FLinearColor::White;
				Color.A = 1.f;
				Put(U, V, Color.ToFColor(true));
			}
		}
		for (const auto& Mark : InMarks)
		{
			const auto At = Mark.Key - Origin;
			for (int32 Y = -MarkRadius; Y <= MarkRadius; ++Y)
			{
				for (int32 X = -MarkRadius; X <= MarkRadius; ++X) Put(At.X + X, At.Y + Y, Mark.Value);
			}
		}
		FImageUtils::SaveImageByExtension(*InPath, FImageView(Pixels.GetData(), Side * Scale, Side * Scale));
	}
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownLandReport, "ChillFarmGame.Reports.TownLand", TileTestUtils::SpecFlags)

bool FTownLandReport::RunTest(const FString& Parameters)
{
	using namespace TownLandReportPrivate;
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
		if (!TestTrue(TEXT("Generated"), TownTestMaps::Generate(Seed, Map, false))) return false;
		const auto& Grid = *Map.Grid;
		const auto& Context = *Map.Context;
		const auto Home = Context.FindHomePlot();
		if (!TestTrue(TEXT("A farm"), Home.IsSet())) return false;

		// What must stay free: the farm alone, or every good farm site as today's village layout has it.
		TArray<bool> FarmOnly, AllSites;
		FarmOnly.Init(false, Grid.GetLayout().NumTiles());
		Keep(FarmOnly, Grid, Home.GetValue(), PlotMargin);
		AllSites = FarmOnly;
		int32 Good = 0;
		for (const auto& Site : Context.FarmSites)
		{
			if (!Site.IsGood(Context.FarmSiteSettings)) continue;
			++Good;
			Keep(AllSites, Grid, Site, 0);
		}

		TArray<int32> Regions;
		TileReachability::ComputeWalkRegions(Grid, Regions);
		const auto Farm = Home->GetCenter();
		const auto FarmIndex = Grid.GetLayout().ToIndex(Farm);
		const FVillageSettings Settings;
		const auto LandFarm = Survey(Grid, FarmOnly);
		const auto LandAll = Survey(Grid, AllSites);

		TArray<FIntPoint> Centres;
		for (int32 Y = Farm.Y - Settings.HomeFar; Y <= Farm.Y + Settings.HomeFar; Y += CentreStep)
		{
			for (int32 X = Farm.X - Settings.HomeFar; X <= Farm.X + Settings.HomeFar; X += CentreStep)
			{
				const auto Tile = FIntPoint(X, Y);
				if (!Grid.Contains(Tile)) continue;
				const int32 Distance = (Tile - Farm).SizeSquared();
				if (Distance < Settings.HomeNear * Settings.HomeNear || Distance > Settings.HomeFar * Settings.HomeFar) continue;
				const auto& Data = Grid.GetTile(Tile);
				const int32 Index = Grid.GetLayout().ToIndex(Tile);
				if (Regions[Index] != Regions[FarmIndex] || !IsBuildType(Data) || Data.IsSlope() || FarmOnly[Index]) continue;
				Centres.Add(Tile);
			}
		}

		const auto MeadowWeight = [&Context](const FIntPoint& InTile)
		{
			return Context.Regions.IsEnabled()
				? Context.Regions.Tiles[Context.ToIndex(InTile)].Weight(ERegionId::Meadow) : 1.f;
		};
		Line(FString::Printf(TEXT("seed %d: farm (%d, %d) level %d, meadow %.2f, %d good sites, %d centres in %d..%d"),
			Seed, Farm.X, Farm.Y, Home->Level, MeadowWeight(Farm), Good, Centres.Num(), Settings.HomeNear, Settings.HomeFar));

		TArray<TPair<FIntPoint, FColor>> Marks;
		for (const int32 Radius : Radii)
		{
			FScratch Scratch;
			// Best centre per rule, the farm alone kept free.
			FBest Best[static_cast<int32>(ERule::Num)];
			FBest BestKept[static_cast<int32>(ERule::Num)];
			int32 Enough[static_cast<int32>(ERule::Num)] = {};
			for (const auto& Centre : Centres)
			{
				const auto Count = Measure(Grid, LandFarm, Centre, Radius, Scratch);
				const auto Kept = Measure(Grid, LandAll, Centre, Radius, Scratch);
				for (int32 Rule = 0; Rule < static_cast<int32>(ERule::Num); ++Rule)
				{
					if (Count.Lots[Rule] >= LotGoal) ++Enough[Rule];
					if (Count.Lots[Rule] > Best[Rule].Lots) Best[Rule] = { Centre, Count.Lots[Rule], Count };
					if (Kept.Lots[Rule] > BestKept[Rule].Lots) BestKept[Rule] = { Centre, Kept.Lots[Rule], Kept };
				}
			}
			const auto One = static_cast<int32>(ERule::OneHeight);
			const auto Own = static_cast<int32>(ERule::OwnHeight);
			const auto Lev = static_cast<int32>(ERule::Levelled);
			Line(FString::Printf(TEXT("seed %d r%d best lots, farm kept: one height %d (area %d), own height %d, levelled %d; ")
				TEXT("all sites kept: %d, %d, %d; centres with %d lots: %d, %d, %d"),
				Seed, Radius, Best[One].Lots, Best[One].Count.SameLevelArea, Best[Own].Lots, Best[Lev].Lots,
				BestKept[One].Lots, BestKept[Own].Lots, BestKept[Lev].Lots, LotGoal, Enough[One], Enough[Own], Enough[Lev]));
			if (Best[Own].Centre == FIntPoint::NoneValue) continue;

			Line(FString::Printf(TEXT("seed %d r%d own-height centre (%d, %d), %d tiles from farm, meadow %.2f: %s"),
				Seed, Radius, Best[Own].Centre.X, Best[Own].Centre.Y, FMath::RoundToInt(static_cast<double>((Best[Own].Centre - Farm).Size())),
				MeadowWeight(Best[Own].Centre), *Describe(Grid, FarmOnly, Best[Own].Centre, Radius)));
			if (!Context.Villages.IsEmpty())
			{
				const auto Today = Measure(Grid, LandFarm, Context.Villages[0], Radius, Scratch);
				Line(FString::Printf(TEXT("seed %d r%d today's centre (%d, %d): one height %d, own height %d, levelled %d"),
					Seed, Radius, Context.Villages[0].X, Context.Villages[0].Y, Today.Lots[One], Today.Lots[Own], Today.Lots[Lev]));
			}
			if (Radius == Radii[0])
			{
				Marks.Add({ Best[One].Centre, FColor::Red });
				Marks.Add({ Best[Own].Centre, FColor::Magenta });
				Marks.Add({ Best[Lev].Centre, FColor::Yellow });
			}
		}
		if (!Context.Villages.IsEmpty()) Marks.Add({ Context.Villages[0], FColor::Cyan });
		Marks.Add({ Farm, FColor::White });
		WritePicture(Directory / FString::Printf(TEXT("TownLand_Seed%d.png"), Seed), Grid, AllSites, Farm, Marks);
	}

	FFileHelper::SaveStringToFile(Report, *(Directory / TEXT("TownLand.txt")));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
