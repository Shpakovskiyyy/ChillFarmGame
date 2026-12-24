// The four built-in regions on the game grid and the original 1024 map. Run ChillFarmGame.World.Regions
// for the numbers and one hillshaded map per seed and size in Saved/Reports.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "ChillFarmGameCharacter.h"
#include "CropSubsystem.h"
#include "FarmSaveGame.h"
#include "FarmSaveSubsystem.h"
#include "FarTerrain.h"
#include "Generation/TileGenerationContext.h"
#include "Generation/TileGenerationPass.h"
#include "RegionLooks.h"
#include "RegionRules.h"
#include "ResourceType.h"
#include "TileReachability.h"
#include "TileTerrain.h"
#include "TileCliffs.h"
#include "TileChunkVisualData.h"
#include "TileVisualGrid.h"
#include "TilesVisualDataSet.h"
#include "TileWorldGenerator.h"
#include "TileWorldSubsystem.h"

#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Misc/Paths.h"
#include "NavigationInvokerComponent.h"
#include "ProceduralMeshComponent.h"
#include "UObject/Package.h"


namespace RegionSpecPrivate
{
	// Include skirts, wet ground, banks and type blends in the comparison with the pre-region renderer.
	uint32 GroundCRC(const FTileGrid& Grid, const FTileTerrainPalette& Palette)
	{
		constexpr int32 Side = 16;
		const auto Last = Grid.GetSize() - FIntPoint(Side, Side);
		uint32 Hash = 0;
		for (const auto& First : { FIntPoint::ZeroValue, Last / 2, Last })
		{
			FTileTerrainMesh Ground, Water;
			TileTerrain::BuildChunk(Grid, {}, Palette, First, First + FIntPoint(Side, Side), Ground, Water);
			Hash = FCrc::MemCrc32(Ground.Colors.GetData(), Ground.Colors.Num() * sizeof(FLinearColor), Hash);
		}
		return Hash;
	}

	// Maximum channel difference in linear RGB, independent of vertex alpha.
	float ColorStep(const FLinearColor& A, const FLinearColor& B)
	{
		return FMath::Max3(FMath::Abs(A.R - B.R), FMath::Abs(A.G - B.G), FMath::Abs(A.B - B.B));
	}

	// Keep the surface fixed across each boundary so a road, a bank or a lone boulder
	// can't hide a change caused by the two strongest regions trading places.
	float BorderColorStep(const FTileGenerationContext& Context, const FTileTerrainPalette& Palette)
	{
		const auto& Layout = Context.GetLayout();
		const auto& Map = Context.Regions;
		auto Flat = FTileGrid(Layout);
		FTileTerrainShape Shape;
		Shape.EdgeWobble = 0.f;
		const auto Paint = TileTerrain::FGroundPaint(Shape, Palette);
		const auto Sample = [&](const FIntPoint& Tile, FVector Normal)
		{
			Flat.ApplyMutation(Tile, FTileMutation().SetType(ETileType::Grass));
			return Paint.Sample(Flat, FVector2D(Tile) + FVector2D(0.5, 0.5), 2.0, Normal);
		};

		auto Largest = 0.f;
		for (int32 I = 0; I < Layout.NumTiles(); ++I)
		{
			if (Map.Tiles[I].Blend == 0.f) continue;
			const auto Tile = Layout.ToTile(I);
			for (const auto& Step : { FIntPoint(1, 0), FIntPoint(0, 1) })
			{
				const auto Next = Tile + Step;
				if (!Layout.Contains(Next) || Map.Primary(I) == Map.Primary(Layout.ToIndex(Next))) continue;
				for (const auto& Normal : { FVector::UpVector, FVector::RightVector })
				{
					Largest = FMath::Max(Largest, ColorStep(Sample(Tile, Normal), Sample(Next, Normal)));
				}
			}
		}
		return Largest;
	}

	// Render the same vertex both ways, away from stitching (which copies the near vertex).
	struct FColorPair
	{
		FLinearColor Near;
		FLinearColor Far;
	};

	FColorPair DrawPoint(const FTileGrid& Grid, const FTileTerrainPalette& Palette, const FIntPoint& Point)
	{
		constexpr int32 Chunk = 8;
		constexpr int32 Span = Chunk * FarTerrain::ChunksPerPatch;
		FTileTerrainShape Shape;
		FTileTerrainMesh Ground, Water;
		TileTerrain::BuildChunk(Grid, Shape, Palette, Point, Point + FIntPoint(1, 1), Ground, Water);
		FProcMeshSection Distant, Sheet;
		FarTerrain::BuildPatch(Grid, Shape, Palette, {}, Chunk, Point / Span, Distant, Sheet);
		return { Ground.Colors[0], Distant.ProcVertexBuffer[0].Color.ReinterpretAsLinear() };
	}

	void CheckColors(FAutomationTestBase& Test, const FTileGenerationContext& Context, FTileTerrainPalette Palette)
	{
		const auto& Grid = Context.Grid;
		const auto& Map = Context.Regions;
		auto Layout = MakeShared<RegionRules::FLayout>();
		Layout->Profiles = Map.Profiles;
		Layout->Field = RegionRules::MakeField(Grid.GetLayout(), Context.MakeStream(RegionRules::LayoutSalt),
			Layout->Profiles);
		Palette.Regions = Layout;
		Palette.bRegions = true;
		const auto Border = BorderColorStep(Context, Palette);
		Test.TestTrue(TEXT("Border changes by at most 0.025 per channel"), Border > 0.f && Border <= 0.025f);

		// In the field's own axes, well clear of even the most bowed borders.
		const FIntPoint Sites[] = { { 1536, 384 }, { 512, 384 }, { 1536, 1888 }, { 512, 1888 } };
		const FVector2f GroundHue[] = { { 80, 110 }, { 90, 150 }, { 15, 40 }, { 12, 32 } };
		const FVector2f RockHue[] = { { 22, 42 }, { 190, 245 }, { 12, 34 }, { 0, 14 } };
		const auto InFamily = [](const FLinearColor& Color, const FVector2f& Range)
		{
			const auto HSV = Color.LinearRGBToHSV();
			return HSV.G > 0.1f && HSV.R >= Range.X && HSV.R <= Range.Y;
		};
		FColorPair Ground[UE_ARRAY_COUNT(Sites)], Rock[UE_ARRAY_COUNT(Sites)];
		auto MaxStep = 0.f, MaxNatural = 0.f;
		for (int32 I = 0; I < UE_ARRAY_COUNT(Sites); ++I)
		{
			const auto Site = Map.Field.Tile(Sites[I].X, Sites[I].Y);
			const auto Point = Site / 32 * 32;
			const auto Pair = Layout->Sample(Point);
			Test.TestTrue(TEXT("Core sample"), Pair.Weight(static_cast<ERegionId>(I)) == 1.f);
			for (int32 Y = -1; Y <= 1; ++Y)
			{
				for (int32 X = -1; X <= 1; ++X)
				{
					const auto Natural = DrawPoint(Grid, Palette, Point + FIntPoint(X, Y) * 32);
					MaxNatural = FMath::Max(MaxNatural, ColorStep(Natural.Near, Natural.Far));
				}
			}

			// Compare identical inputs even where the local peaks never reach the pine belt.
			const auto First = Point - FIntPoint(10, 10);
			const auto End = Point + FIntPoint(42, 42);
			auto Window = Grid.CopyWindow(First, End);
			const auto Draw = [&](ETileType Type, uint8 Height)
			{
				const auto Edit = FTileMutation().SetType(Type).SetHeight(Height).SetSlope(0).SetWater(0);
				for (int32 Y = First.Y; Y < End.Y; ++Y)
				{
					for (int32 X = First.X; X < End.X; ++X) Window.ApplyMutation({ X, Y }, Edit);
				}
				const auto Colors = DrawPoint(Window, Palette, Point);
				MaxStep = FMath::Max(MaxStep, ColorStep(Colors.Near, Colors.Far));
				return Colors;
			};
			Ground[I] = Draw(ETileType::Grass, 12);
			Rock[I] = Draw(ETileType::Rock, 36);
			for (const auto& Color : { Ground[I].Near, Ground[I].Far })
			{
				Test.TestTrue(TEXT("Regional ground hue"), InFamily(Color, GroundHue[I]));
			}
			for (const auto& Color : { Rock[I].Near, Rock[I].Far })
			{
				Test.TestTrue(TEXT("Regional rock hue"), InFamily(Color, RockHue[I]));
			}
			for (int32 J = 0; J < I; ++J)
			{
				Test.TestTrue(TEXT("Distinct ground"), ColorStep(Ground[I].Near, Ground[J].Near) >= 0.10f
					&& ColorStep(Ground[I].Far, Ground[J].Far) >= 0.10f);
				Test.TestTrue(TEXT("Distinct rock"), ColorStep(Rock[I].Near, Rock[J].Near) >= 0.08f
					&& ColorStep(Rock[I].Far, Rock[J].Far) >= 0.08f);
			}
			if (Pair.Primary == ERegionId::Badlands)
			{
				const auto Band = Draw(ETileType::Rock, 38);
				Test.TestTrue(TEXT("Orange strata"), Band.Near.G > Rock[I].Near.G + 0.1f
					&& Band.Far.G > Rock[I].Far.G + 0.1f);
			}
			const auto High = Draw(ETileType::Rock, 90);
			for (const auto& Color : { High.Near, High.Far })
			{
				Test.TestEqual(TEXT("Only the pine summit is white"), Color.GetMin() > 0.95f,
					Pair.Primary == ERegionId::Mountains);
			}
		}
		Test.TestTrue(TEXT("Near and far within one byte on matching slopes"), MaxStep <= 1.f / 255.f);
		Test.TestTrue(TEXT("Near and far on generated terrain"), MaxNatural <= 0.08f);
		Test.AddInfo(FString::Printf(TEXT("Seed %d max RGB step border %.5f, near/far flat %.5f, generated %.5f"),
			Context.Seed, Border, MaxStep, MaxNatural));
	}

	// Use the same GenerationTest resource set on both maps, without changing any class default.
	bool Generate(FTileGenerationContext& Context, TArray<const UTileGenerationPass*> Passes,
		const TileTestUtils::FTestWorldData& Data, UResourceSet* Resources, double& Seconds,
		TArray<uint8>* Raw = nullptr, TArray<uint8>* Wet = nullptr)
	{
		Context.Biomes = Data.Biomes;
		Context.DefaultRuleSet = Data.DefaultRules;
		Context.FarmSiteSettings = GetDefault<ATileWorldGenerator>()->GetFarmSiteSettings();
		for (auto*& Pass : Passes)
		{
			const auto* ResourcePass = Cast<UResourcePass>(Pass);
			if (!ResourcePass || !Resources) continue;
			auto* Copy = DuplicateObject<UResourcePass>(ResourcePass, GetTransientPackage());
			Copy->ResourceSet = Resources;
			Pass = Copy;
		}

		FTilePassRun Run(Passes, Context);
		while (Run.RunNext())
		{
			if (!Raw) continue;
			if (Run.GetNextStepName() == TEXT("Water"))
			{
				for (const auto& Tile : Context.Grid.GetTiles()) Raw->Add(Tile.Height);
			}
			else if (Wet && !Context.WaterBody.IsEmpty() && Wet->IsEmpty())
			{
				for (const auto& Tile : Context.Grid.GetTiles()) Wet->Add(Tile.IsWater() ? Tile.Height : MAX_uint8);
			}
		}
		Seconds = 0.0;
		for (const auto& Step : Run.GetStepTimes()) Seconds += Step.Value;
		return Run.IsValid() && Context.WaterBody.Num() == Context.GetLayout().NumTiles();
	}

	bool IsRiver(const FTileGenerationContext& Context, int32 Index)
	{
		return Context.Grid.GetTiles()[Index].IsWater() && Context.WaterBody[Index] == INDEX_NONE;
	}

	// Measure river paths and ponds including both diagonals, without the width of the
	// rivers, whose banks may run on. Leave out broad lakes so they cannot mask a failure.
	int32 LongestStraight(const FTileGenerationContext& Context, const TSet<int32>& Excluded)
	{
		const auto& Layout = Context.GetLayout();
		TBitArray<> Path(false, Layout.NumTiles());
		for (const auto& River : Context.Rivers)
		{
			for (const int32 Index : River) Path[Index] = true;
		}
		const auto Wet = [&](int32 Index)
		{
			if (!Context.Grid.GetTiles()[Index].IsWater()) return false;
			const int32 Body = Context.WaterBody[Index];
			return Body == INDEX_NONE ? static_cast<bool>(Path[Index]) : !Excluded.Contains(Body);
		};
		const FIntPoint Directions[] = { { 1, 0 }, { 0, 1 }, { 1, 1 }, { 1, -1 } };
		int32 Longest = 0;
		for (int32 Index = 0; Index < Layout.NumTiles(); ++Index)
		{
			if (!Wet(Index)) continue;
			const auto Tile = Layout.ToTile(Index);
			for (const auto& Direction : Directions)
			{
				const auto Back = Tile - Direction;
				if (Layout.Contains(Back) && Wet(Layout.ToIndex(Back))) continue;
				int32 Run = 1;
				auto Next = Tile + Direction;
				while (Layout.Contains(Next) && Wet(Layout.ToIndex(Next)))
				{
					++Run;
					Next += Direction;
				}
				Longest = FMath::Max(Longest, Run);
			}
		}
		return Longest;
	}

	// Single dry tiles standing in a river: water on at least three sides, one of them a river.
	int32 CountRiverTeeth(const FTileGenerationContext& Context)
	{
		const auto& Layout = Context.GetLayout();
		int32 Teeth = 0;
		for (int32 Index = 0; Index < Layout.NumTiles(); ++Index)
		{
			if (Context.Grid.GetTiles()[Index].IsWater()) continue;
			int32 Wet = 0;
			auto bRiver = false;
			for (const auto& Offset : FTileGrid::GetCardinalOffsets())
			{
				const auto Next = Layout.ToTile(Index) + Offset;
				if (!Layout.Contains(Next)) continue;
				const int32 NextIndex = Layout.ToIndex(Next);
				if (Context.Grid.GetTiles()[NextIndex].IsWater()) ++Wet;
				bRiver |= IsRiver(Context, NextIndex);
			}
			constexpr int32 WetSidesOfTooth = 3;
			if (bRiver && Wet >= WetSidesOfTooth) ++Teeth;
		}
		return Teeth;
	}

	struct FDrainage
	{
		int32 Sources = 0;
		int32 Junctions = 0;
		int32 Outlets = 0;
		int32 Broken = 0;
		int32 Widened = 0;
		int32 FromRange = 0;
		int32 Meadow = 0;
		int32 RangeToMeadow = 0;
		int32 LongRivers = 0;
		int32 Narrow = 0;
	};

	// The priority flood has no preferred compass direction. Follow each spring to
	// an actual shore or edge, checking each directed step against the finished tiles.
	FDrainage MeasureDrainage(const FTileGenerationContext& Context)
	{
		const auto& Layout = Context.GetLayout();
		const auto Tiles = Context.Grid.GetTiles();
		TSet<int32> Outlets, Junctions;
		TMap<int32, int32> Upstream;
		TMultiMap<int32, int32> Edges;
		for (const auto& Edge : Context.WaterNeverAbove) Edges.Add(Edge.Key, Edge.Value);
		FDrainage Result;
		for (const auto& River : Context.Rivers)
		{
			++Result.Sources;
			if (River.IsEmpty())
			{
				++Result.Broken;
				continue;
			}
			const auto bMountain = Context.Regions.Primary(River[0]) == ERegionId::Mountains;
			if (bMountain) ++Result.FromRange;
			auto bMeadow = false;
			const auto Last = Layout.ToTile(River.Last());
			auto bDrains = Last.X == 0 || Last.Y == 0 || Last.X == Layout.Size.X - 1 || Last.Y == Layout.Size.Y - 1;
			for (int32 I = 0; I < River.Num(); ++I)
			{
				const int32 Index = River[I];
				bMeadow |= Context.Regions.Primary(Index) == ERegionId::Meadow;
				if (!IsRiver(Context, Index)) ++Result.Broken;
				if (I > 0)
				{
					const int32 Prev = River[I - 1];
					const auto D = Layout.ToTile(Index) - Layout.ToTile(Prev);
					if (FMath::Abs(D.X) + FMath::Abs(D.Y) != 1 || !Edges.FindPair(Prev, Index)) ++Result.Broken;
					if (Upstream.FindOrAdd(Index, Prev) != Prev) Junctions.Add(Index);
				}
				for (auto It = Edges.CreateConstKeyIterator(Index); It; ++It)
				{
					if (I == River.Num() - 1 && Tiles[It.Value()].IsWater()
						&& Context.WaterBody[It.Value()] != INDEX_NONE) bDrains = true;
				}
			}
			if (!bDrains) ++Result.Broken;
			if (bMeadow) ++Result.Meadow;
			if (bMeadow && bMountain) ++Result.RangeToMeadow;
			Outlets.Add(River.Last());
		}
		for (const auto& River : Context.Rivers)
		{
			if (River.IsEmpty()) continue;
			const auto Width = [&](int32 Index)
			{
				int32 Count = 1;
				for (auto It = Edges.CreateConstKeyIterator(Index); It; ++It)
				{
					if (IsRiver(Context, It.Value()) && !Upstream.Contains(It.Value())) ++Count;
				}
				return Count;
			};
			const int32 SourceWidth = Width(River[0]);
			if (Width(River.Last()) > SourceWidth) ++Result.Widened;

			// A short spring can reach a lake before its first bank. Check every
			// mature river in the reach below the last scheduled increase in width.
			const auto* Water = GetDefault<ULakesAndRiversPass>();
			const int32 FullWidth = (Water->MaxRiverWidth - 1) * Water->WidenEvery;
			if (River.Num() < FullWidth + Water->WidenEvery) continue;
			++Result.LongRivers;
			int32 Widest = 0;
			for (int32 I = FullWidth; I < River.Num(); ++I) Widest = FMath::Max(Widest, Width(River[I]));
			if (Widest <= SourceWidth) ++Result.Narrow;
		}
		// Every widened tile must also belong to a routed river.
		TSet<int32> Routed;
		for (const auto& River : Context.Rivers)
		{
			for (const int32 Index : River) Routed.Add(Index);
		}
		for (const auto& Edge : Context.WaterNeverAbove) if (Routed.Contains(Edge.Key)) Routed.Add(Edge.Value);
		for (int32 I = 0; I < Tiles.Num(); ++I) if (IsRiver(Context, I) && !Routed.Contains(I)) ++Result.Broken;
		Result.Junctions = Junctions.Num();
		Result.Outlets = Outlets.Num();
		return Result;
	}

	struct FSizeRange
	{
		int32 Count = 0;
		int32 Smallest = 0;
		int32 Largest = 0;

		void Add(int32 Size)
		{
			++Count;
			Smallest = Count == 1 ? Size : FMath::Min(Smallest, Size);
			Largest = FMath::Max(Largest, Size);
		}
	};

	struct FWaterMix
	{
		FSizeRange Lakes, Ponds, Mains, Streams;
		TSet<int32> LargeBodies;
		int32 LakeRegions = 0;
		int32 Crossings = 0;
		int32 Tributaries = 0;
		int32 AutumnStreams = 0;
		int32 FallingStreams = 0;
		int32 BadMouths = 0;
		int32 NarrowMains = 0;
		int32 WideStreams = 0;
		int32 SharedMains = 0;
		int32 MainWidth = 0;
		int32 StreamWidth = 0;
		int32 LongestSliver = 0;

		FString Describe(int32 Seed) const
		{
			return FString::Printf(TEXT("Seed %d lakes %d (%d-%d) across %d regions, ponds %d (%d-%d), ")
				TEXT("mains %d (%d-%d), crossings %d, streams %d (%d-%d), tributaries %d, ")
				TEXT("bad mouths %d, narrow mains %d, wide streams %d, shared mains %d, widths %d/%d, sliver %d"),
				Seed, Lakes.Count, Lakes.Smallest, Lakes.Largest, LakeRegions, Ponds.Count, Ponds.Smallest,
				Ponds.Largest, Mains.Count, Mains.Smallest, Mains.Largest, Crossings, Streams.Count,
				Streams.Smallest, Streams.Largest, Tributaries, BadMouths, NarrowMains, WideStreams, SharedMains,
				MainWidth, StreamWidth, LongestSliver);
		}
	};

	// Count only the new channel upstream of a join. A short tributary cannot borrow
	// length or width from the main stem, even though its route continues to the outlet.
	FWaterMix MeasureMix(const FTileGenerationContext& Context)
	{
		FWaterMix Mix;
		TMap<int32, int32> Sizes;
		for (const int32 Body : Context.WaterBody) if (Body != INDEX_NONE) ++Sizes.FindOrAdd(Body);
		TSet<ERegionId> Regions;
		for (const auto& Basin : Sizes)
		{
			if (Basin.Value >= 3000)
			{
				Mix.Lakes.Add(Basin.Value);
				Mix.LargeBodies.Add(Basin.Key);
				Regions.Add(Context.Regions.Primary(Basin.Key));
			}
			else
			{
				Mix.Ponds.Add(Basin.Value);
			}
		}
		Mix.LakeRegions = Regions.Num();

		// A strip one tile wide with the same lake on both sides is visible even on the overview.
		const auto& Layout = Context.GetLayout();
		for (int32 I = 0; I < Context.WaterBody.Num(); ++I)
		{
			const int32 Body = Context.WaterBody[I];
			if (Body == INDEX_NONE || !Mix.LargeBodies.Contains(Body)) continue;
			for (const auto& Step : { FIntPoint(1, 0), FIntPoint(0, 1) })
			{
				const auto Across = FIntPoint(Step.Y, Step.X);
				auto Tile = Layout.ToTile(I) + Across;
				int32 Run = 0;
				while (Layout.Contains(Tile + Across) && !Context.Grid.GetTile(Tile).IsWater()
					&& Context.WaterBody[Layout.ToIndex(Tile - Across)] == Body
					&& Context.WaterBody[Layout.ToIndex(Tile + Across)] == Body)
				{
					++Run;
					Tile += Step;
				}
				Mix.LongestSliver = FMath::Max(Mix.LongestSliver, Run);
			}
		}

		TSet<int32> Channels, Seen, Main;
		for (const auto& Path : Context.Rivers) for (const int32 Index : Path) Channels.Add(Index);
		TMap<int32, int32> Banks;
		TSet<int32> LakeMouths;
		for (const auto& Edge : Context.WaterNeverAbove)
		{
			const int32 Body = Context.WaterBody[Edge.Value];
			if (Sizes.FindRef(Body) >= 3000) LakeMouths.Add(Edge.Key);
			if (Body == INDEX_NONE && !Channels.Contains(Edge.Value)) ++Banks.FindOrAdd(Edge.Key);
		}

		for (int32 I = 0; I < Context.Rivers.Num(); ++I)
		{
			const auto& Path = Context.Rivers[I];
			if (Path.IsEmpty()) continue;
			int32 Length = 0, Wide = 0;
			int32 Autumn = 0, Drops = 0;
			auto bMeadow = false;
			const auto bMain = I < Context.MainRiverCount;
			for (const int32 Index : Path)
			{
				if (Seen.Contains(Index)) break;
				Seen.Add(Index);
				if (bMain) Main.Add(Index);
				if (Context.Regions.Tiles[Index].Weight(ERegionId::Autumn) >= 0.9f)
				{
					++Autumn;
					if (Length > 0 && Context.Regions.Tiles[Path[Length - 1]].Weight(ERegionId::Autumn) >= 0.9f
						&& Context.Grid.GetTiles()[Path[Length - 1]].Height > Context.Grid.GetTiles()[Index].Height)
					{
						++Drops;
					}
				}
				bMeadow |= Context.Regions.Primary(Index) == ERegionId::Meadow;
				const int32 Width = 1 + Banks.FindRef(Index);
				int32& Widest = bMain ? Mix.MainWidth : Mix.StreamWidth;
				Widest = FMath::Max(Widest, Width);
				if (Width >= 4) ++Wide;
				++Length;
			}
			const auto bLake = LakeMouths.Contains(Path.Last());
			if (bMain)
			{
				Mix.Mains.Add(Length);
				if (Length != Path.Num()) ++Mix.SharedMains;
				if (bMeadow && Context.Regions.Primary(Path[0]) == ERegionId::Mountains) ++Mix.Crossings;
				const auto Last = Layout.ToTile(Path.Last());
				if (!bLake && Last.X && Last.Y && Last.X < Layout.Size.X - 1 && Last.Y < Layout.Size.Y - 1)
				{
					++Mix.BadMouths;
				}
				if (Wide < Length / 4) ++Mix.NarrowMains;
			}
			else
			{
				Mix.Streams.Add(Length);
				if (Autumn >= 120)
				{
					++Mix.AutumnStreams;
					if (Drops) ++Mix.FallingStreams;
				}
				if (Wide) ++Mix.WideStreams;
				if (bLake || Main.Contains(Path.Last())) ++Mix.Tributaries;
			}
		}
		return Mix;
	}

	struct FLakeShore
	{
		int32 Area = 0;
		int32 Shore = 0;
		int32 Tips = 0;
		int32 Steep = 0;
		double Roughness = 0.0;
		double Ellipse = 0.0;
		double Elongation = 0.0;
		int32 CapeDepth = 0;
	};

	// Check the local rise too, including a low spot behind the first bank.
	bool IsSteepBank(const FTileGrid& Grid, const TMap<FIntPoint, int32>& Distance,
		FIntPoint Point, int32 Ring, int32 Level)
	{
		const int32 Height = Grid.GetTile(Point).Height;
		if (Height > Level + Ring / 2) return true;
		for (int32 Y = -2; Y <= 2; ++Y)
		{
			for (int32 X = -2; X <= 2; ++X)
			{
				const auto Near = Point + FIntPoint(X, Y);
				const auto* D = Distance.Find(Near);
				if (!D || *D >= Ring || *D > 4) continue;
				const auto& Lower = Grid.GetTile(Near);
				if (!Lower.IsWater() && Height > Lower.Height + 1) return true;
			}
		}
		return false;
	}

	// A straight shore bisects a disc centred on an exposed tile edge. Average the squared
	// imbalance along the shore so small, sharp turns count more than a long gentle bend.
	FLakeShore MeasureShore(const FTileGenerationContext& Context, int32 Body)
	{
		const auto& Layout = Context.GetLayout();
		const auto InLake = [&](FIntPoint Tile)
		{
			return Layout.Contains(Tile) && Context.WaterBody[Layout.ToIndex(Tile)] == Body;
		};
		FLakeShore Result;
		auto Min = Layout.ToTile(Body);
		auto Max = Min;
		auto Sum = FVector2D::ZeroVector;
		auto XX = 0.0, YY = 0.0, XY = 0.0;
		int32 Edges = 0;
		constexpr int32 Probe = 10;
		constexpr int32 BankWidth = 6;
		TMap<FIntPoint, int32> Distance;
		for (int32 I = 0; I < Context.WaterBody.Num(); ++I)
		{
			if (Context.WaterBody[I] != Body) continue;
			++Result.Area;
			const auto Tile = Layout.ToTile(I);
			const auto P = FVector2D(Tile);
			Sum += P;
			XX += P.X * P.X;
			YY += P.Y * P.Y;
			XY += P.X * P.Y;
			Min = Min.ComponentMin(Tile);
			Max = Max.ComponentMax(Tile);
			int32 Exposed = 0;
			for (const auto& Step : FTileGrid::GetCardinalOffsets())
			{
				if (InLake(Tile + Step)) continue;
				++Exposed;
				int32 Balance = 0, Samples = 0;
				for (int32 Y = -Probe; Y <= Probe; ++Y)
				{
					for (int32 X = -Probe; X <= Probe; ++X)
					{
						const auto D = FIntPoint(X, Y);
						if ((D * 2 - Step).SizeSquared() > FMath::Square(2 * Probe)) continue;
						Balance += InLake(Tile + D) ? 1 : -1;
						++Samples;
					}
				}
				Result.Roughness += FMath::Square(100.0 * Balance / Samples);
			}
			if (!Exposed) continue;
			Edges += Exposed;
			++Result.Shore;
			if (Exposed == 3) ++Result.Tips;
			for (int32 Y = -Probe; Y <= Probe; ++Y)
			{
				for (int32 X = -Probe; X <= Probe; ++X)
				{
					const auto Next = Tile + FIntPoint(X, Y);
					if (!Layout.Contains(Next) || InLake(Next)) continue;
					int32& D = Distance.FindOrAdd(Next, Probe);
					D = FMath::Min(D, FMath::Max(FMath::Abs(X), FMath::Abs(Y)));
				}
			}
		}
		Result.Roughness /= FMath::Max(1, Edges);
		Result.Ellipse = 4.0 * Result.Area / (UE_DOUBLE_PI * (Max.X - Min.X + 1) * (Max.Y - Min.Y + 1));

		// Axis ratio from the two principal variances. Rotating a lake cannot make it a different shape.
		XX -= Sum.X * Sum.X / Result.Area;
		YY -= Sum.Y * Sum.Y / Result.Area;
		XY -= Sum.X * Sum.Y / Result.Area;
		const auto Gap = FVector2D(XX - YY, 2.0 * XY).Size();
		Result.Elongation = FMath::Sqrt((XX + YY + Gap) / (XX + YY - Gap));

		// A cape has dry ground well inside a chord between two arms of the same lake.
		const auto ReachesLake = [&](FIntPoint Point, FIntPoint Step)
		{
			for (auto P = Point + Step; P.X >= Min.X && P.X <= Max.X && P.Y >= Min.Y && P.Y <= Max.Y; P += Step)
			{
				if (InLake(P)) return true;
			}
			return false;
		};
		const int32 Level = Context.Grid.GetTiles()[Body].Height;
		for (const auto& Pair : Distance)
		{
			const auto& Land = Context.Grid.GetTile(Pair.Key);
			if (Land.IsWater()) continue;
			if (Pair.Value <= BankWidth && IsSteepBank(Context.Grid, Distance, Pair.Key, Pair.Value, Level))
			{
				++Result.Steep;
			}
			if (Pair.Value <= Result.CapeDepth) continue;
			const FIntPoint Directions[] = { { 1, 0 }, { 0, 1 }, { 1, 1 }, { 1, -1 } };
			for (const auto& Step : Directions)
			{
				if (!ReachesLake(Pair.Key, Step) || !ReachesLake(Pair.Key, FIntPoint::ZeroValue - Step)) continue;
				Result.CapeDepth = Pair.Value;
				break;
			}
		}
		return Result;
	}

	FString WaterCounts(const FTileGenerationContext& Context)
	{
		FString Counts;
		for (int32 R = 0; R < Context.Regions.Profiles.Num(); ++R)
		{
			const auto Id = static_cast<ERegionId>(R);
			int32 Rivers = 0, Lakes = 0, Seas = 0, RiverTiles = 0, LakeTiles = 0;
			for (const auto& Path : Context.Rivers)
			{
				if (!Path.IsEmpty() && Context.Regions.Primary(Path[0]) == Id) ++Rivers;
			}
			for (int32 I = 0; I < Context.WaterBody.Num(); ++I)
			{
				if (!Context.Grid.GetTiles()[I].IsWater() || Context.Regions.Primary(I) != Id) continue;
				if (Context.WaterBody[I] == I)
				{
					const auto bSea = Context.Regions.At(I).bUseSeaLevel
						&& Context.HeightField[I] <= Context.WaterLevel;
					if (bSea)
					{
						++Seas;
					}
					else
					{
						++Lakes;
					}
				}
				if (Context.WaterBody[I] != INDEX_NONE)
				{
					++LakeTiles;
				}
				else
				{
					++RiverTiles;
				}
			}
			Counts += FString::Printf(TEXT(" %d/%d (%d/%d tiles)"), Rivers, Lakes, RiverTiles, LakeTiles);
			if (Seas) Counts += FString::Printf(TEXT(" plus %d seas included in wet tiles"), Seas);
		}
		return Counts;
	}

	bool CheckWaterLevels(const FTileGenerationContext& Context)
	{
		const auto Tiles = Context.Grid.GetTiles();
		for (const auto& Edge : Context.WaterNeverAbove)
		{
			if (Tiles[Edge.Value].Height > Tiles[Edge.Key].Height) return false;
		}
		for (int32 I = 0; I < Tiles.Num(); ++I)
		{
			if (!Tiles[I].IsWater()) continue;
			const auto Tile = Context.GetLayout().ToTile(I);
			for (const auto& Offset : FTileGrid::GetCardinalOffsets())
			{
				const auto* Land = Context.Grid.FindTile(Tile + Offset);
				if (Land && !Land->IsWater() && Land->Height < Tiles[I].Height) return false;
			}
		}
		return true;
	}

	struct FAreas
	{
		int32 Count = 0;
		int32 SmallTiles = 0;
		int32 Largest = 0;
		int32 Longest = 0;
	};

	// Four-connected components. Length is the longer map-axis span, a lower bound on
	// the length of a connected path, so a compact patch cannot pass by tile count.
	template <typename Predicate>
	FAreas Measure(const FTileGridLayout& Layout, Predicate Includes,
		TFunction<void(TConstArrayView<int32>, int32)> Visit = {})
	{
		FAreas Result;
		TArray<bool> Seen;
		Seen.Init(false, Layout.NumTiles());
		TArray<int32> Queue;
		for (int32 Start = 0; Start < Layout.NumTiles(); ++Start)
		{
			if (Seen[Start] || !Includes(Start, Start)) continue;
			++Result.Count;
			Queue.Reset();
			Queue.Add(Start);
			Seen[Start] = true;
			auto Min = Layout.ToTile(Start);
			auto Max = Min;
			for (int32 Head = 0; Head < Queue.Num(); ++Head)
			{
				const auto Tile = Layout.ToTile(Queue[Head]);
				Min.X = FMath::Min(Min.X, Tile.X);
				Min.Y = FMath::Min(Min.Y, Tile.Y);
				Max.X = FMath::Max(Max.X, Tile.X);
				Max.Y = FMath::Max(Max.Y, Tile.Y);
				for (const auto& Offset : FTileGrid::GetCardinalOffsets())
				{
					if (!Layout.Contains(Tile + Offset)) continue;
					const int32 Next = Layout.ToIndex(Tile + Offset);
					if (Seen[Next] || !Includes(Start, Next)) continue;
					Seen[Next] = true;
					Queue.Add(Next);
				}
			}
			const int32 Span = 1 + FMath::Max(Max.X - Min.X, Max.Y - Min.Y);
			if (Visit) Visit(Queue, Span);
			if (Queue.Num() < 30) Result.SmallTiles += Queue.Num();
			Result.Largest = FMath::Max(Result.Largest, Queue.Num());
			Result.Longest = FMath::Max(Result.Longest, Span);
		}
		return Result;
	}

	void CheckCanyons(FAutomationTestBase& Test, const FTileGenerationContext& Context)
	{
		const auto& Layout = Context.GetLayout();
		const auto Tiles = Context.Grid.GetTiles();
		const auto& Map = Context.Regions;
		const auto Core = [&](int32 I) { return Map.Tiles[I].Weight(ERegionId::Badlands) >= 0.9f; };
		const int32 Base = FMath::FloorToInt32(Map.Profile(ERegionId::Badlands).BaseLevel);
		int32 Tops = 0;
		TSet<int32> Tiers;
		Measure(Layout, [&](int32 Start, int32 I)
		{
			return Core(I) && !Tiles[I].IsSlope() && Tiles[I].Height >= Base + 8
				&& Tiles[I].Height == Tiles[Start].Height;
		}, [&](TConstArrayView<int32> Group, int32)
		{
			if (Group.Num() < 300) return;
			// A broad ledge on a flank is not a summit.
			for (const int32 I : Group)
			{
				const auto Tile = Layout.ToTile(I);
				for (const auto& Step : FTileGrid::GetCardinalOffsets())
				{
					const auto* Next = Context.Grid.FindTile(Tile + Step);
					if (Next && Next->Height > Tiles[I].Height) return;
				}
			}
			++Tops;
			Tiers.Add(Tiles[Group[0]].Height);
		});

		// Count a continuous run of qualifying three-tile drops once per
		// transect. Summing the two axes gives length along the tile edges.
		int32 Length = 0, Tallest = 0;
		for (int32 I = 0; I < Tiles.Num(); ++I)
		{
			if (!Core(I)) continue;
			const auto Tile = Layout.ToTile(I);
			for (const auto& Step : { FIntPoint(1, 0), FIntPoint(0, 1) })
			{
				const auto Drop = [&](FIntPoint A)
				{
					const auto B = A + Step * 3;
					if (!Layout.Contains(A) || !Layout.Contains(B)) return 0;
					if (!Core(Layout.ToIndex(A)) || !Core(Layout.ToIndex(B))) return 0;
					return FMath::Abs(Tiles[Layout.ToIndex(A)].Height - Tiles[Layout.ToIndex(B)].Height);
				};
				const int32 Rise = Drop(Tile);
				Tallest = FMath::Max(Tallest, Rise);
				if (Rise >= 6 && Drop(Tile - Step) < 6) ++Length;
			}
		}

		// All floors share a datum. Across the longest connected one sample
		// the shortest of four chords through each tile of the sandy wash.
		const auto Floor = [&](int32 I) { return Core(I) && Tiles[I].Height == Base && !Tiles[I].IsSlope(); };
		TArray<int32> Network;
		int32 Longest = 0;
		Measure(Layout, [&](int32, int32 I) { return Floor(I); }, [&](TConstArrayView<int32> Group, int32 Span)
		{
			if (Span <= Longest) return;
			Longest = Span;
			Network.Reset();
			Network.Append(Group.GetData(), Group.Num());
		});
		TArray<float> Widths;
		const FIntPoint Axes[] = { { 1, 0 }, { 0, 1 }, { 1, 1 }, { 1, -1 } };
		for (const int32 I : Network)
		{
			if (Tiles[I].Type != ETileType::Sand) continue;
			auto Width = MAX_flt;
			for (const auto& Step : Axes)
			{
				int32 Run = 1;
				for (const int32 Sign : { -1, 1 })
				{
					auto Next = Layout.ToTile(I) + Step * Sign;
					while (Layout.Contains(Next) && Floor(Layout.ToIndex(Next)))
					{
						++Run;
						Next += Step * Sign;
					}
				}
				Width = FMath::Min(Width, Run * FVector2f(Step).Size());
			}
			Widths.Add(Width);
		}
		Widths.Sort();
		const auto Median = Widths.IsEmpty() ? 0.f : Widths[Widths.Num() / 2];
		Test.AddInfo(FString::Printf(TEXT("Seed %d tops %d tiers %d, walls %d max %d/3, floor span %d, ")
			TEXT("sand %d median width %.1f"), Context.Seed, Tops, Tiers.Num(), Length, Tallest,
			Longest, Widths.Num(), Median));
		Test.TestTrue(TEXT("Five flat tops of 300 tiles at least eight levels up"), Tops >= 5 && Tiers.Num() >= 2);
		Test.TestTrue(TEXT("Steep canyon walls"), Length > 0 && Tallest >= 6);
		Test.TestTrue(TEXT("Connected canyon floor and sandy wash"), Longest >= 250 && Median >= 8.f);
	}

	// Check every transect across the valley, summing both regions on the range side
	// at a junction. Check the two end borders along the outer edges of the map too.
	bool CheckBorders(const FTileGenerationContext& Context)
	{
		const auto& Field = Context.Regions.Field;
		const int32 Width = Field.Size.X;
		int32 Junctions = 0;
		for (int32 Y = 0; Y < Field.Size.Y; ++Y)
		{
			int32 Blend = 0, Between = 0, MountainWidth = 0;
			for (int32 X = 0; X < Width; ++X)
			{
				const auto& Pair = Context.Regions.Tiles[Context.ToIndex(Field.Tile(X, Y))];
				if (Context.Regions.Sample(Field.Tile(X, Y)) != Pair) return false;
				auto Sum = 0.f, Range = 0.f, First = 0.f, Second = 0.f, Other = 0.f;
				auto Scale = 0.f;
				auto bAllWeights = true;
				Field.ForEachWeight(X, Y, [&](ERegionId Id, float Weight)
				{
					Sum += Weight;
					bAllWeights &= Pair.Weight(Id) == Weight;
					Scale += Weight * Context.Regions.Profile(Id).HeightScale;
					if (Id == ERegionId::Mountains || Id == ERegionId::Badlands) Range += Weight;
					if (Id == Pair.Primary)
					{
						First = Weight;
					}
					else if (Id == Pair.Secondary)
					{
						Second = Weight;
					}
					else
					{
						Other = FMath::Max(Other, Weight);
					}
				});
				const int32 Index = Context.ToIndex(Field.Tile(X, Y));
				const auto Blended = Context.Regions.Blend(Index, &FRegionSettings::HeightScale);
				if (!bAllWeights || !FMath::IsNearlyEqual(Scale, Blended, 1.e-6f)) return false;
				if (!FMath::IsNearlyEqual(Sum, 1.f, 1.e-6f) || First < Second || Second < Other) return false;
				if (!FMath::IsNearlyEqual(Pair.Blend, Second / (First + Second))) return false;
				if (Other > 0.f) ++Junctions;
				if (Range >= 0.5f) ++MountainWidth;
				if (Range > 0.f && Range < 1.f) ++Blend;
				if (Range > 0.1f && Range < 0.9f) ++Between;
			}
			if (Between < 50 || Blend > 150) return false;
			const int32 Outer = (Width - 1024) / 2;
			const int32 MountainCell = MountainWidth - Outer;
			const int32 MeadowCell = Width - MountainWidth - Outer;
			if (MountainCell < 300 || MountainCell > 600) return false;
			if (MeadowCell < 300 || MeadowCell > 600) return false;
		}
		if (Width == 1024) return Junctions == 0;
		for (const int32 X : { 0, Width - 1 })
		{
			int32 Blend = 0, Between = 0;
			for (int32 Y = 0; Y < Field.Size.Y; ++Y)
			{
				const auto& Pair = Context.Regions.Tiles[Context.ToIndex(Field.Tile(X, Y))];
				if (Pair.Blend > 0.f) ++Blend;
				if (Pair.Blend > 0.1f) ++Between;
			}
			if (Between < 50 || Blend > 150) return false;
		}
		return Junctions > 0;
	}

	// Flood 70 cardinal steps from both banks of the actual primary-id boundary. Report the
	// raw relief too, since the terrace pass limits ledges on the finished map.
	FString BorderSteps(FAutomationTestBase& Test, const FTileGenerationContext& Context,
		TConstArrayView<uint8> Heights, TConstArrayView<int32> Steps, ERegionId A, ERegionId B)
	{
		const auto& Layout = Context.GetLayout();
		const auto& Map = Context.Regions;
		const auto Tiles = Context.Grid.GetTiles();
		TArray<uint8> Distance;
		Distance.Init(255, Layout.NumTiles());
		int32 Divide = 0;
		TArray<int32> Queue;
		for (int32 I = 0; I < Layout.NumTiles(); ++I)
		{
			if (Map.Tiles[I].Primary != A) continue;
			const auto Tile = Layout.ToTile(I);
			for (const auto& Offset : FTileGrid::GetCardinalOffsets())
			{
				if (!Layout.Contains(Tile + Offset)) continue;
				const int32 J = Layout.ToIndex(Tile + Offset);
				if (Map.Tiles[J].Primary != B) continue;
				Divide = FMath::Max(Divide, FMath::Abs(Tiles[I].Height - Tiles[J].Height));
				if (Distance[I]) Queue.Add(I);
				if (Distance[J]) Queue.Add(J);
				Distance[I] = Distance[J] = 0;
			}
		}

		int32 Raw = 0, Final = 0;
		for (int32 Head = 0; Head < Queue.Num(); ++Head)
		{
			const int32 I = Queue[Head];
			const auto Tile = Layout.ToTile(I);
			for (const auto& Offset : FTileGrid::GetCardinalOffsets())
			{
				if (!Layout.Contains(Tile + Offset)) continue;
				const int32 J = Layout.ToIndex(Tile + Offset);
				if (Distance[I] < 70 && Distance[J] == 255)
				{
					Distance[J] = Distance[I] + 1;
					Queue.Add(J);
				}
				if (Distance[J] > 70) continue;
				Raw = FMath::Max(Raw, FMath::Abs(Heights[I] - Heights[J]));
				Final = FMath::Max(Final, FMath::Abs(Tiles[I].Height - Tiles[J].Height));
			}
		}
		const int32 Limit = FMath::Max(Steps[static_cast<int32>(A)], Steps[static_cast<int32>(B)]);
		Test.TestTrue(FString::Printf(TEXT("Border %d-%d step %d within core ledges %d"),
			static_cast<int32>(A), static_cast<int32>(B), Final, Limit), Final <= Limit);
		return FString::Printf(TEXT("%d/%d/%d"), Raw, Final, Divide);
	}

	bool CheckFarm(const FTileGenerationContext& Context)
	{
		const int32 Size = Context.FarmSiteSettings.PlotSize;
		const auto* First = Context.Grid.FindTile(Context.ChosenFarmSite);
		if (!First) return false;
		for (int32 Y = 0; Y < Size; ++Y)
		{
			for (int32 X = 0; X < Size; ++X)
			{
				const auto Tile = Context.ChosenFarmSite + FIntPoint(X, Y);
				const auto* Data = Context.Grid.FindTile(Tile);
				if (!Data || !TileFarmSites::IsFlatLand(*Data) || Data->Height != First->Height) return false;
				if (Context.Regions.Tiles[Context.ToIndex(Tile)].Weight(ERegionId::Meadow) < 0.9f) return false;
			}
		}
		return true;
	}

	// Flood down from all summits together. When two islands first touch, this level
	// is the highest saddle to the higher summit. Equal tops share one representative.
	TArray<int32> FindSummits(const FTileGrid& Grid, double Meadow)
	{
		const auto& Layout = Grid.GetLayout();
		const auto Tiles = Grid.GetTiles();
		TArray<TArray<int32>> Levels;
		Levels.SetNum(256);
		const int32 Minimum = FMath::CeilToInt32(Meadow + 40.0);
		for (int32 I = 0; I < Tiles.Num(); ++I)
		{
			if (Tiles[I].Height >= Minimum - 15) Levels[Tiles[I].Height].Add(I);
		}
		TArray<int32> Parent, Peaks;
		Parent.Init(INDEX_NONE, Tiles.Num());
		const auto Root = [&](int32 I)
		{
			while (I != Parent[I])
			{
				Parent[I] = Parent[Parent[I]];
				I = Parent[I];
			}
			return I;
		};
		for (int32 H = 255; H >= Minimum - 15; --H)
		{
			for (const int32 Index : Levels[H])
			{
				Parent[Index] = Index;
				const auto Tile = Layout.ToTile(Index);
				for (int32 Y = -1; Y <= 1; ++Y)
				{
					for (int32 X = -1; X <= 1; ++X)
					{
						const auto Other = Tile + FIntPoint(X, Y);
						if (!Layout.Contains(Other)) continue;
						const int32 Next = Layout.ToIndex(Other);
						if (Parent[Next] == INDEX_NONE) continue;
						int32 A = Root(Index), B = Root(Next);
						if (A == B) continue;
						if (Tiles[A].Height > Tiles[B].Height) Swap(A, B);
						if (Tiles[A].Height >= Minimum && Tiles[A].Height - H >= 15) Peaks.Add(A);
						Parent[A] = B;
					}
				}
			}
		}
		for (int32 I = 0; I < Tiles.Num(); ++I) if (Parent[I] == I && Tiles[I].Height >= Minimum) Peaks.Add(I);
		return Peaks;
	}

	bool WriteMap(const FTileGenerationContext& Context, const TSet<int32>& LargeBodies)
	{
		const auto& Layout = Context.GetLayout();
		const auto Tiles = Context.Grid.GetTiles();
		const auto Level = [&](int32 X, int32 Y)
		{
			const int32 Index = FMath::Clamp(X, 0, Layout.Size.X - 1)
				+ Layout.Size.X * FMath::Clamp(Y, 0, Layout.Size.Y - 1);
			return Tiles[Index].Height + (Tiles[Index].IsSlope() ? 0.5f : 0.f);
		};

		TArray<FColor> Pixels;
		Pixels.SetNumUninitialized(Layout.NumTiles());
		const auto& Field = Context.Regions.Field;
		for (int32 I = 0; I < Layout.NumTiles(); ++I)
		{
			const int32 X = I % Field.Size.X;
			const int32 Y = I / Field.Size.X;
			const auto Point = Field.Tile(X, Y);
			const int32 Index = Layout.ToIndex(Point);
			const auto& Tile = Tiles[Index];
			if (Tile.IsWater())
			{
				Pixels[Index] = IsRiver(Context, Index) ? FColor(33, 150, 216) : FColor(26, 118, 183);
				continue;
			}

			// Light from the north-west. Combine local relief at a ledge with the gradient
			// across several terraces so both the cliff faces and the range stand out.
			const auto Gradient = [&](int32 D)
			{
				return Level(Point.X + D, Point.Y) - Level(Point.X - D, Point.Y)
					+ Level(Point.X, Point.Y + D) - Level(Point.X, Point.Y - D);
			};
			const auto Shade = FMath::Clamp(1.f + 0.08f * Gradient(2) + 0.025f * Gradient(10), 0.35f, 1.65f);
			const auto H = Level(Point.X, Point.Y);
			const auto Meadow = FLinearColor(0.31f, 0.47f, 0.095f) * (0.62f + 0.21f * FMath::Min(H, 3.f));
			const auto Pine = FMath::Lerp(FLinearColor(0.025f, 0.12f, 0.085f),
				FLinearColor(0.68f, 0.72f, 0.64f), FMath::SmoothStep(10.f, 72.f, H));
			const auto Tint = [&](ERegionId Id)
			{
				switch (Id)
				{
					case ERegionId::Mountains: return Pine;
					case ERegionId::Autumn: return FLinearColor(0.82f, 0.36f, 0.055f);
					case ERegionId::Badlands:
						if (Tile.Type == ETileType::Sand && H < 2.f) return FLinearColor(1.f, 0.68f, 0.32f);
						return FMath::Lerp(FLinearColor(0.77f, 0.28f, 0.10f), FLinearColor(0.58f, 0.09f, 0.04f),
							FMath::SmoothStep(1.f, 16.f, H));
					default: return Meadow;
				}
			};
			auto Color = FLinearColor::Black;
			Field.ForEachWeight(X, Y, [&](ERegionId Id, float Weight) { Color += Tint(Id) * Weight; });
			Color *= Shade;
			Color.A = 1.f;
			Pixels[Index] = Color.ToFColor(true);
		}

		// Outline the chosen farm and mark the home tile at its centre.
		FTileFarmSite Farm;
		Farm.Min = Context.ChosenFarmSite;
		Farm.Size = Context.FarmSiteSettings.PlotSize;
		if (Layout.Contains(Farm.Min) && Layout.Contains(Farm.GetMax()))
		{
			for (int32 Y = 0; Y < Farm.Size; ++Y)
			{
				for (int32 X = 0; X < Farm.Size; ++X)
				{
					const auto Tile = Farm.Min + FIntPoint(X, Y);
					if (X > 0 && Y > 0 && X < Farm.Size - 1 && Y < Farm.Size - 1 && Tile != Farm.GetCenter()) continue;
					Pixels[Layout.ToIndex(Tile)] = FColor::White;
				}
			}
		}

		const auto Directory = FPaths::ProjectSavedDir() / TEXT("Reports");
		IFileManager::Get().MakeDirectory(*Directory, true);
		const auto Path = Directory / (Layout.Size.X == 2048
			? FString::Printf(TEXT("T072_map_%d.png"), Context.Seed)
			: FString::Printf(TEXT("Regions_%d_Seed%d.png"), Layout.Size.X, Context.Seed));
		if (!FImageUtils::SaveImageByExtension(*Path, FImageView(Pixels.GetData(), Layout.Size.X, Layout.Size.Y)))
		{
			return false;
		}
		if (Layout.Size.X != 2048) return true;

		constexpr int32 Side = 400;
		int32 Number = 0;
		for (const int32 Body : LargeBodies)
		{
			const auto Centre = Layout.ToTile(Body);
			const int32 Left = FMath::Clamp(Centre.X - Side / 2, 0, Layout.Size.X - Side);
			const int32 Top = FMath::Clamp(Centre.Y - Side / 2, 0, Layout.Size.Y - Side);
			TArray<FColor> Crop;
			Crop.Reserve(Side * Side);
			for (int32 Y = Top; Y < Top + Side; ++Y)
			{
				Crop.Append(Pixels.GetData() + Y * Layout.Size.X + Left, Side);
			}
			const auto File = Directory / FString::Printf(TEXT("T068_lakes_%d_%d.png"), Context.Seed, ++Number);
			if (!FImageUtils::SaveImageByExtension(*File, FImageView(Crop.GetData(), Side, Side))) return false;
		}
		return true;
	}
}

BEGIN_DEFINE_SPEC(FRegionSpec, "ChillFarmGame.World.Regions", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FRegionSpec)

void FRegionSpec::Define()
{
	using namespace RegionSpecPrivate;

	It("dresses instances by region weight and leaves maps without regions alone", [this]()
	{
		const RegionRules::FLayout Neutral;
		TestTrue(TEXT("Neutral look"), RegionLooks::Pick(Neutral, FIntPoint(5, 5), 7).Materials.IsEmpty());

		const auto Grid = TileTestUtils::MakeLayout(2048, 2048);
		RegionRules::FLayout Layout;
		Layout.Profiles = RegionRules::BuiltInProfiles();
		Layout.Field = RegionRules::MakeField(Grid, FRandomStream(1), Layout.Profiles);
		// Across the divide between the valley and the range, in the field's own axes.
		for (int32 X = 800; X <= 1248; X += 32)
		{
			const auto Tile = Layout.Field.Tile(X, 384);
			const auto Pair = Layout.Sample(Tile);
			int32 Primary = 0;
			constexpr int32 Draws = 2000;
			for (int32 Seed = 0; Seed < Draws; ++Seed)
			{
				Primary += &RegionLooks::Pick(Layout, Tile, Seed) == &Layout.Profile(Pair.Primary) ? 1 : 0;
			}
			TestNearlyEqual(TEXT("Share of the primary region"), Primary / static_cast<float>(Draws),
				Pair.Weight(Pair.Primary), 0.05f);
		}

		const auto Source = FSoftObjectPath(TEXT("/Game/A.A"));
		const auto Other = FSoftObjectPath(TEXT("/Game/D.D"));
		FRegionSettings Profile;
		auto& Swap = Profile.Materials.AddDefaulted_GetRef();
		Swap.From = TSoftObjectPtr<UMaterialInterface>(Source);
		Swap.To.Emplace(FSoftObjectPath(TEXT("/Game/B.B")));
		Swap.To.Emplace(FSoftObjectPath(TEXT("/Game/C.C")));
		TSet<FSoftObjectPath> Choices;
		for (int32 Seed = 0; Seed < 64; ++Seed)
		{
			const auto Choice = RegionLooks::Material(Profile, Source, Seed);
			TestTrue(TEXT("Stable choice"), Choice == RegionLooks::Material(Profile, Source, Seed));
			Choices.Add(Choice);
			TestTrue(TEXT("Other materials stay"), RegionLooks::Material(Profile, Other, Seed).IsNull());
		}
		TestEqual(TEXT("Every choice used"), Choices.Num(), 2);
		TestTrue(TEXT("Full ground cover"), RegionLooks::Grows(Profile, 3));
		Profile.GroundCover = 0.f;
		TestFalse(TEXT("Bare ground"), RegionLooks::Grows(Profile, 3));
	});

	It("draws each region's rocks in place of the limestone, the same on the same tile", [this]()
	{
		const auto Profiles = RegionRules::BuiltInProfiles();
		const FSoftObjectPath Limestone(TEXT("/Game/ChillFarmGame/World/Rocks/SM_RockLimestoneMedium01.SM_RockLimestoneMedium01"));
		constexpr uint32 Draws = 400;
		for (int32 I = 0; I < static_cast<int32>(ERegionId::Count); ++I)
		{
			const auto& Profile = Profiles[I];
			const bool bDry = I == static_cast<int32>(ERegionId::Badlands);
			for (const bool bNearWater : { false, true })
			{
				for (const int32 Level : { 3, Profile.SnowLine - 1, Profile.SnowLine })
				{
					for (uint32 Seed = 0; Seed < Draws; ++Seed)
					{
						const auto* Rock = RegionLooks::Rock(Profile, Limestone, Level, bNearWater, Seed);
						if (!TestNotNull(TEXT("A rock for every region"), Rock)) return;
						TestTrue(TEXT("Same seed, same rock"), Rock == RegionLooks::Rock(Profile, Limestone, Level, bNearWater, Seed));
						const auto Mesh = Rock->Mesh.ToSoftObjectPath().GetAssetName();
						if (Level < Profile.SnowLine) TestFalse(TEXT("No snow-capped rock under the snow line"), Mesh == TEXT("SM_GlacialErratic"));
						if (bDry)
						{
							TestTrue(TEXT("Neither moss nor snow in the badlands"),
								Mesh != TEXT("SM_MossyRock") && Mesh != TEXT("SM_GlacialErratic"));
						}
					}
				}
			}
			TestNull(TEXT("Other meshes stay"), RegionLooks::Rock(Profile, FSoftObjectPath(TEXT("/Game/A.A")), 3, false, 1));
		}

		const FBox Old(FVector(-50.0, -40.0, 0.0), FVector(50.0, 40.0, 80.0));
		const FBox New(FVector(-100.0, -90.0, 0.0), FVector(100.0, 90.0, 130.0));
		for (uint32 Seed = 0; Seed < 64; ++Seed)
		{
			const double Scale = RegionLooks::RockScale(Old, New, Seed);
			TestTrue(TEXT("As wide as the old rock, within a seventh and a bit"), Scale > 0.4 && Scale < 0.62);
		}
	});

	It("cuts flat washes below several caprock tiers", [this]()
	{
		const auto Profiles = RegionRules::BuiltInProfiles();
		const auto& Dry = Profiles[static_cast<int32>(ERegionId::Badlands)];
		const auto Sample = [&](int32 X, int32 Y, uint32 Seed)
		{
			return RegionRules::MesaLevels(FVector2f(X, Y), Seed, Dry.MesaSpacing,
				Dry.CanyonWidth, Dry.MesaHeight, 0.5f);
		};
		TSet<int32> Caps;
		int32 Washes = 0, Changed = 0;
		for (int32 Y = 0; Y < 512; ++Y)
		{
			for (int32 X = 0; X < 512; ++X)
			{
				const auto H = Sample(X, Y, 87);
				if (H < RegionRules::WashDepthLevels) ++Washes;
				if (H >= 10.f && Sample(X + 1, Y, 87) == H && Sample(X, Y + 1, 87) == H)
				{
					Caps.Add(FMath::FloorToInt32(H));
				}
				if (FMath::Abs(H - Sample(X, Y, 88)) >= 8.f) ++Changed;
			}
		}
		TestTrue(TEXT("Several flat tiers"), Caps.Num() >= 2 && Caps.Num() <= 3);
		TestTrue(TEXT("Sandy channels"), Washes > 0);
		TestTrue(TEXT("The seed moves whole mesas"), Changed > 512 * 512 / 10);
	});

	It("keeps a downhill signal on rocky shelves", [this]()
	{
		const auto Profiles = RegionRules::BuiltInProfiles();
		const auto& Hills = Profiles[static_cast<int32>(ERegionId::Autumn)];
		auto Highest = 0.f, Lowest = MAX_flt;
		int32 Ledges = 0;
		const auto Sample = [&](int32 X, int32 Y, float Grain)
		{
			return RegionRules::HillLevels(FVector2D(X, Y) / Hills.HillScale,
				Hills.HillHeight, Hills.ShelfHeight, Grain);
		};
		for (int32 Y = 0; Y < 512; ++Y)
		{
			for (int32 X = 0; X < 512; ++X)
			{
				const auto H = Sample(X, Y, 0.f);
				Highest = FMath::Max(Highest, H);
				Lowest = FMath::Min(Lowest, H);
				if (FMath::Abs(H - Sample(X + 1, Y, 0.f)) > 1.f) ++Ledges;
			}
		}
		TestTrue(TEXT("Hills with short ledges"), Highest - Lowest >= 10.f && Ledges > 0);
		TestTrue(TEXT("The flood still sees the grade"), Sample(40, 13, 0.3f) < Sample(40, 13, 0.4f));
	});

	const auto CheckSeam = [this](bool bCliff)
	{
		const auto Layout = TileTestUtils::MakeLayout(23, 21, FVector(500, -1200, 300));
		auto Grid = FTileGrid(Layout);
		for (int32 I = 0; I < Layout.NumTiles(); ++I)
		{
			const auto Tile = Layout.ToTile(I);
			const int32 Rise = bCliff ? 3 * FMath::Clamp(Tile.X - 9, 0, 6) : Tile.X + Tile.Y;
			Grid.ApplyMutation(Tile, FTileMutation().SetType(ETileType::Rock).SetHeight(22 + Rise));
		}
		FTileTerrainShape Shape;
		FTileTerrainPalette Palette;
		Palette.bRegions = true;
		FTileTerrainMesh Ground, Water;
		TileTerrain::BuildChunk(Grid, Shape, Palette, { 8, 8 }, { 16, 16 }, Ground, Water);
		auto* Component = NewObject<UProceduralMeshComponent>();
		Component->CreateMeshSection_LinearColor(0, Ground.Positions, Ground.Triangles, Ground.Normals,
			Ground.UV0, Ground.UV1, {}, {}, Ground.Colors, {}, false, false);
		TMap<FIntPoint, FTileChunkVisualData> Near;
		Near.FindOrAdd(FIntPoint(1, 1)).Terrain = Component;
		FProcMeshSection Far, River;
		FarTerrain::BuildPatch(Grid, Shape, Palette, Near, 8, FIntPoint::ZeroValue, Far, River);

		// Count only referenced vertices. Check the projected area as well as positions
		// so a second sheet under the streamed chunk cannot pass the seam check.
		TSet<FVector> Drawn;
		auto Area = 0.0;
		const auto& Indices = Far.ProcIndexBuffer;
		for (int32 I = 0; I < Indices.Num(); I += 3)
		{
			const auto& A = Far.ProcVertexBuffer[Indices[I]].Position;
			const auto& B = Far.ProcVertexBuffer[Indices[I + 1]].Position;
			const auto& C = Far.ProcVertexBuffer[Indices[I + 2]].Position;
			Area += ((C - A) ^ (B - A)).Z * 0.5;
			Drawn.Add(A);
			Drawn.Add(B);
			Drawn.Add(C);
		}
		TestEqual(TEXT("Only the missing area"), Area, (Layout.NumTiles() - 64) * FMath::Square(100.0));
		int32 Missing = 0;
		for (int32 I = 0; I < Ground.Positions.Num(); ++I)
		{
			const auto& UV = Ground.UV0[I];
			if (UV.X != 8 && UV.X != 16 && UV.Y != 8 && UV.Y != 16) continue;
			if (!Drawn.Contains(Ground.Positions[I])) ++Missing;
		}
		TestEqual(TEXT("Unmatched border samples"), Missing, 0);
	};
	It("stitches a streamed chunk to the distant ground on every side", [CheckSeam]() { CheckSeam(false); });
	It("stitches an eighteen level cliff across streamed edges", [CheckSeam]() { CheckSeam(true); });

	It("continues a shore across the seam even when all wet tiles are streamed", [this]()
	{
		const auto Layout = TileTestUtils::MakeLayout(16, 8);
		auto Grid = FTileGrid(Layout);
		for (int32 I = 0; I < Layout.NumTiles(); ++I)
		{
			const auto Tile = Layout.ToTile(I);
			const auto Type = Tile.X == 7 && Tile.Y >= 2 && Tile.Y <= 5 ? ETileType::Water : ETileType::Grass;
			Grid.ApplyMutation(Tile, FTileMutation().SetType(Type).SetHeight(1));
		}
		FTileTerrainShape Shape;
		FTileTerrainPalette Palette;
		Palette.bRegions = true;
		FTileTerrainMesh Ground, Water;
		TileTerrain::BuildChunk(Grid, Shape, Palette, { 0, 0 }, { 8, 8 }, Ground, Water);
		auto* Component = NewObject<UProceduralMeshComponent>();
		Component->CreateMeshSection_LinearColor(0, Ground.Positions, Ground.Triangles, Ground.Normals,
			Ground.UV0, Ground.UV1, {}, {}, Ground.Colors, {}, false, false);
		TMap<FIntPoint, FTileChunkVisualData> Near;
		Near.FindOrAdd(FIntPoint::ZeroValue).Terrain = Component;
		FProcMeshSection Far, River;
		FarTerrain::BuildPatch(Grid, Shape, Palette, Near, 8, FIntPoint::ZeroValue, Far, River);
		TSet<FVector> Sheet;
		for (const uint32 I : River.ProcIndexBuffer) Sheet.Add(River.ProcVertexBuffer[I].Position);
		int32 Shared = 0;
		for (int32 I = 0; I < Water.Positions.Num(); ++I)
		{
			if (Water.UV0[I].X != 8.0) continue;
			++Shared;
			TestTrue(TEXT("Matching water surface"), Sheet.Contains(Water.Positions[I]));
		}
		TestTrue(TEXT("Shore reaches the seam"), Shared > 0);
	});

	It("builds navigation around the farmer inside the streamed ground", [this]()
	{
		const auto* Farmer = GetDefault<AChillFarmGameCharacter>();
		const auto* Invoker = Farmer->FindComponentByClass<UNavigationInvokerComponent>();
		if (!TestNotNull(TEXT("Navigation invoker"), Invoker)) return;
		TestTrue(TEXT("Active on spawn"), Invoker->bAutoActivate);
		TestTrue(TEXT("Local generation with a removal margin"), Invoker->GetGenerationRadius() > 0.f
			&& Invoker->GetGenerationRadius() < Invoker->GetRemovalRadius()
			&& Invoker->GetRemovalRadius() < GetDefault<ATileVisualGrid>()->StreamRadius);
	});

	It("refuses a different map size before applying any saved changes", [this]()
	{
		auto* Tiles = NewObject<UTileWorldSubsystem>();
		Tiles->SetGrid(TileTestUtils::MakeGrid({ TEXT("G") }));
		auto* Crops = NewObject<UCropSubsystem>();
		Crops->BindToTileWorld(*Tiles);
		auto* Saves = NewObject<UFarmSaveSubsystem>();
		Saves->Bind(*Tiles, *Crops, nullptr);
		auto* Old = NewObject<UFarmSaveGame>();
		Saves->Capture(*Old);
		// Keep the hash identical so size alone must reject the save.
		Old->MapSize = FIntPoint(1024, 1024);
		auto& Edit = Old->Tiles.AddDefaulted_GetRef();
		Edit.Coordinates = FIntPoint::ZeroValue;
		Edit.Tile.Type = ETileType::Water;
		FString Error;
		TestFalse(TEXT("Refused"), Saves->Apply(*Old, &Error));
		TestTrue(TEXT("Reports the old dimensions"), Error.Contains(TEXT("1024 x 1024")));
		TestTrue(TEXT("No edit applied"), Tiles->GetGrid().GetTiles()[0].Type == ETileType::Grass);
	});

	It("keeps a small rectangular grid entirely in the meadow", [this]()
	{
		const auto Layout = TileTestUtils::MakeLayout(23, 19);
		const auto Map = RegionRules::Generate(Layout, FRandomStream(5), RegionRules::BuiltInProfiles());
		TestEqual(TEXT("One pair per tile"), Map.Tiles.Num(), Layout.NumTiles());
		FTileGrid Grid(Layout);
		FTileGenerationContext Context(Grid, 5);
		Context.Regions = Map;
		NewObject<UTerrainNoisePass>()->Execute(Context);
		NewObject<UElevationPass>()->Execute(Context);
		NewObject<ULakesAndRiversPass>()->Execute(Context);
		TestTrue(TEXT("No river"), Context.Rivers.IsEmpty());
		for (const auto& Pair : Map.Tiles) TestEqual(TEXT("Meadow"), Pair.Weight(ERegionId::Meadow), 1.f);
	});

	const auto CheckMap = [this](int32 Seed, int32 Size, uint32 ExpectedColorCRC)
	{
		const auto Name = FString::Printf(TEXT("generates a meadow valley and mountain range for seed %d at %d"),
			Seed, Size);
		It(Name, [this, Seed, Size, ExpectedColorCRC]()
		{
			TileTestUtils::FTestWorldData Data;
			Data.Biomes = LoadObject<UBiomeTypeDataSet>(nullptr,
				TEXT("/Game/ChillFarmGame/GenerationTest/DA_BiomesSet.DA_BiomesSet"));
			Data.DefaultRules = LoadObject<UTilesGenerationRuleSet>(nullptr,
				TEXT("/Game/ChillFarmGame/GenerationTest/TileGenerationRules/")
				TEXT("DA_Tiles_GenerationRules_Default.DA_Tiles_GenerationRules_Default"));
			if (!TestTrue(TEXT("GenerationTest data"), Data.Biomes && Data.DefaultRules)) return;
			auto* Resources = LoadObject<UResourceSet>(nullptr,
				TEXT("/Game/ChillFarmGame/GenerationTest/DA_ResourceSet.DA_ResourceSet"),
				nullptr, LOAD_NoWarn | LOAD_Quiet);

			const auto* Generator = GetDefault<ATileWorldGenerator>();
			auto Layout = Generator->MakeLayout();
			const auto bGameSize = Layout.Size == FIntPoint(2048, 2048)
				&& Layout.TileSize == 100.f && Layout.LevelHeight == 100.f;
			if (!TestTrue(TEXT("2048 metres square"), bGameSize)) return;
			Layout.Size = FIntPoint(Size, Size);
			const int32 Total = Layout.NumTiles();
			const auto* Visuals = LoadObject<UTilesVisualDataSet>(nullptr,
				TEXT("/Game/ChillFarmGame/GenerationTest/DA_Tiles_Visuals.DA_Tiles_Visuals"));
			if (!TestNotNull(TEXT("GenerationTest art"), Visuals)) return;
			const auto Palette = ATileVisualGrid::ReadTerrainPalette(*Visuals);
			double OffTime, OnTime;
			int32 OffRivers = 0;
			{
				// Compare the off switch against the generator's unaugmented pass list, tile for tile.
				TArray<const UTileGenerationPass*> Original;
				for (const UTileGenerationPass* Pass : Generator->GetPasses()) Original.Add(Pass);
				FTileGrid Baseline(Layout);
				{
					// Release the per-tile fields before running the second pipeline.
					FTileGenerationContext Before(Baseline, Seed);
					double BaselineTime;
					const auto bBaseline = Generate(Before, Original, Data, Resources, BaselineTime);
					if (!TestTrue(TEXT("Original pipeline"), bBaseline)) return;
				}

				FTileGrid Disabled(Layout);
				FTileGenerationContext Off(Disabled, Seed);
				const auto bDisabled = Generate(Off, Generator->MakePassList(false), Data, Resources, OffTime);
				if (!TestTrue(TEXT("Regions off"), bDisabled)) return;
				TestFalse(TEXT("No layout when off"), Off.Regions.IsEnabled());
				int32 Differences = 0;
				for (int32 I = 0; I < Total; ++I)
				{
					if (Baseline.GetTiles()[I] != Disabled.GetTiles()[I]) ++Differences;
					if (IsRiver(Off, I)) ++OffRivers;
				}
				TestEqual(TEXT("Changed tiles when off"), Differences, 0);
				const uint32 ColorCRC = GroundCRC(Disabled, Palette);
				TestEqual(TEXT("Original off vertex colours"), ColorCRC, ExpectedColorCRC);
				AddInfo(FString::Printf(TEXT("%d seed %d off ground CRC %08x"), Size, Seed, ColorCRC));
				AddInfo(FString::Printf(TEXT("%d seed %d regions off CRC %08x"), Size, Seed,
					UFarmSaveSubsystem::HashTiles(Disabled.GetTiles())));
				AddInfo(TEXT("Off rivers/lakes") + WaterCounts(Off));
				TestTrue(TEXT("Reference rivers present"), OffRivers > 0);
			}

			FTileGrid Grid(Layout);
			FTileGenerationContext Context(Grid, Seed);
			TArray<uint8> Raw, Wet;
			const auto bEnabled = Generate(Context, Generator->MakePassList(true), Data, Resources, OnTime, &Raw, &Wet);
			if (!TestTrue(TEXT("Regions on"), bEnabled)) return;
			TArray<uint8> Surface;
			Surface.Reserve(Total * 3);
			for (const auto& Tile : Grid.GetTiles())
			{
				Surface.Add(Tile.Height);
				Surface.Add(static_cast<uint8>(Tile.Slope));
				Surface.Add(Tile.IsWater());
			}
			AddInfo(FString::Printf(TEXT("%d seed %d surface CRC %08x"), Size, Seed,
				FCrc::MemCrc32(Surface.GetData(), Surface.Num())));
			AddInfo(FString::Printf(TEXT("%d seed %d generation off %.3f s, on %.3f s (%.2fx)"),
				Size, Seed, OffTime, OnTime, OnTime / FMath::Max(OffTime, 0.000001)));
			const auto& Map = Context.Regions;
			if (!TestEqual(TEXT("One pair per tile"), Map.Tiles.Num(), Total)) return;
			const auto& Range = Map.Profile(ERegionId::Mountains);
			TestEqual(TEXT("Original pine line"), Range.TreeLine, 29);
			TestEqual(TEXT("Original snow line"), Range.SnowLine, 48);
			TestTrue(TEXT("Strongest pair, unit weight sum, 300 to 600 m cells, 50 to 150 m blend"),
				CheckBorders(Context));
			AddInfo(TEXT("Meadow, mountains, autumn, badlands rivers/lakes") + WaterCounts(Context));
			{
				auto Passes = Generator->MakePassList(true);
				const int32 End = Passes.IndexOfByPredicate([](const UTileGenerationPass* Pass)
				{
					return Pass && Pass->IsA<ULakesAndRiversPass>();
				});
				if (!TestTrue(TEXT("Water pass present"), End != INDEX_NONE)) return;
				Passes.SetNum(End + 1);
				FTileGrid Check(Layout);
				FTileGenerationContext Repeat(Check, Seed);
				TArray<uint8> Heights, Water;
				double Time;
				const auto bRepeat = Generate(Repeat, Passes, Data, Resources, Time, &Heights, &Water);
				if (!TestTrue(TEXT("Repeat through water"), bRepeat)) return;
				TestTrue(TEXT("Same layout, elevation, water and flow for the seed"),
					Repeat.Regions.Tiles == Map.Tiles && Heights == Raw && Water == Wet
					&& Repeat.WaterBody == Context.WaterBody
					&& Repeat.WaterNeverAbove == Context.WaterNeverAbove && Repeat.Rivers == Context.Rivers);
			}

			const auto Tiles = Grid.GetTiles();
			const auto Mountain = [&](int32 I) { return Map.Tiles[I].Weight(ERegionId::Mountains) >= 0.9f; };
			const auto Meadow = [&](int32 I) { return Map.Tiles[I].Weight(ERegionId::Meadow) >= 0.9f; };
			TArray<int32> Counts, Springs, Basins;
			Counts.Init(0, Map.Profiles.Num());
			Springs.Init(0, Map.Profiles.Num());
			Basins.Init(0, Map.Profiles.Num());
			TArray<double> Area;
			Area.Init(0.0, Map.Profiles.Num());
			for (const auto& River : Context.Rivers)
			{
				if (!River.IsEmpty()) ++Springs[static_cast<int32>(Map.Primary(River[0]))];
			}
			int32 WetBadlands = 0, WrongBiome = 0;
			int32 MountainTiles = 0, MeadowTiles = 0, MeadowRivers = 0;
			int32 MountainSum = 0, MeadowSum = 0, Peak = 0;
			int32 Histograms[static_cast<int32>(ERegionId::Count)][256] = {};
			int32 CoreCounts[static_cast<int32>(ERegionId::Count)] = {};
			int32 CoreSteps[static_cast<int32>(ERegionId::Count)] = {};
			int32 Snow = 0, LowSnow = 0, Bare = 0, WrongSnow = 0;
			auto bWeights = true;
			auto bLevels = true;
			for (int32 I = 0; I < Total; ++I)
			{
				const auto& Pair = Map.Tiles[I];
				const auto Id = Pair.Primary;
				const int32 Region = static_cast<int32>(Id);
				++Counts[Region];
				if (Context.WaterBody[I] == I) ++Basins[Region];
				if (Map.Profile(Id).RiverAmount > 0.f) Area[Region] += Map.Blend(I, &FRegionSettings::RiverAmount);
				bWeights &= Pair.Blend >= 0.f && Pair.Blend <= 0.5f && (Pair.Blend == 0.f || Id != Pair.Secondary)
					&& Counts.IsValidIndex(static_cast<int32>(Pair.Secondary));
				const int32 Height = Tiles[I].Height;
				const int32 TopLevel = TileData::GetTopLevel(Tiles[I]);
				bLevels &= Tiles[I].IsGenerated() && TopLevel <= Map.Profile(ERegionId::Mountains).MaxLevel;
				if (Pair.Weight(Id) >= 0.9f)
				{
					++CoreCounts[Region];
					++Histograms[Region][Height];
					const auto Edge = [&](int32 J)
					{
						if (Map.Tiles[J].Weight(Id) < 0.9f) return;
						CoreSteps[Region] = FMath::Max(CoreSteps[Region], FMath::Abs(Height - Tiles[J].Height));
					};
					if (I >= Size) Edge(I - Size);
					if (I % Size) Edge(I - 1);
				}
				if (Id == ERegionId::Badlands && Tiles[I].IsWater()) ++WetBadlands;
				if (Pair.Blend == 0.f && !Tiles[I].IsWater())
				{
					const auto Biome = Tiles[I].Biome;
					if (Id == ERegionId::Badlands && Biome != EBiomeType::Desert) ++WrongBiome;
					if (Id == ERegionId::Autumn && Biome != EBiomeType::Forest && Biome != EBiomeType::Plains)
					{
						++WrongBiome;
					}
				}
				if (Height > Range.TreeLine && Height <= Range.SnowLine
					&& Tiles[I].Type == ETileType::Rock) ++Bare;
				const auto Point = Layout.ToTile(I);
				if (TileTerrain::SnowCover(Map, Pair, FVector2D(Point), Height, 1.0) > 0.f)
				{
					++Snow;
					if (Height <= Map.Blend(I, &FRegionSettings::SnowLine)) ++LowSnow;
					if (Id != ERegionId::Mountains) ++WrongSnow;
				}
				if (Id != ERegionId::Mountains && TileTerrain::SnowCover(Map, Pair, FVector2D(Point), 255, 1.0) > 0.f)
				{
					++WrongSnow;
				}
				if (Mountain(I))
				{
					++MountainTiles;
					MountainSum += Height;
					Peak = FMath::Max(Peak, Height);
				}
				if (!Meadow(I)) continue;
				++MeadowTiles;
				MeadowSum += Height;
				if (IsRiver(Context, I)) ++MeadowRivers;
			}
			for (int32 I = 0; I < Area.Num(); ++I)
			{
				const int32 TilesForWater = FMath::RoundToInt32(Area[I] * Map.Profiles[I].SourceDensityScale);
				const int32 Expected = GetDefault<ULakesAndRiversPass>()->GetRiverTarget(TilesForWater);
				TestEqual(TEXT("Springs match the area's river density"), Springs[I], Expected);
				TestTrue(TEXT("Lakes in each wet region only"), (Basins[I] > 0) == (Area[I] > 0.0));
			}
			TestTrue(TEXT("Valid strongest pair and secondary share"), bWeights);
			TestEqual(TEXT("No water in the badlands"), WetBadlands, 0);
			TestEqual(TEXT("Lowland core biomes"), WrongBiome, 0);
			if (Size == 2048)
			{
				CheckCanyons(*this, Context);
				CheckColors(*this, Context, Palette);
				const auto Share = [&](ERegionId Id) { return Counts[static_cast<int32>(Id)] * 100.0 / Total; };
				AddInfo(FString::Printf(TEXT("Seed %d meadow %.2f%%, mountains %.2f%%, autumn %.2f%%, badlands %.2f%%"),
					Seed, Share(ERegionId::Meadow), Share(ERegionId::Mountains),
					Share(ERegionId::Autumn), Share(ERegionId::Badlands)));
				for (const int32 Count : Counts) TestTrue(TEXT("At least 10% per region"), Count >= Total / 10);
				AddInfo(FString::Printf(TEXT("Seed %d max step within 70 (raw/final/divide) meadow-pine %s, ")
					TEXT("meadow-autumn %s, autumn-pine %s, autumn-dry %s, pine-dry %s"), Seed,
					*BorderSteps(*this, Context, Raw, CoreSteps, ERegionId::Meadow, ERegionId::Mountains),
					*BorderSteps(*this, Context, Raw, CoreSteps, ERegionId::Meadow, ERegionId::Autumn),
					*BorderSteps(*this, Context, Raw, CoreSteps, ERegionId::Autumn, ERegionId::Mountains),
					*BorderSteps(*this, Context, Raw, CoreSteps, ERegionId::Autumn, ERegionId::Badlands),
					*BorderSteps(*this, Context, Raw, CoreSteps, ERegionId::Mountains, ERegionId::Badlands)));
			}
			TestTrue(TEXT("Generated terrain within regional cap"), bLevels);
			if (!TestTrue(TEXT("Both cores present"), MountainTiles > 0 && MeadowTiles > 0)) return;
			const auto Mean = static_cast<double>(MeadowSum) / MeadowTiles;
			const auto Summits = FindSummits(Grid, Mean);
			TArray<FTileCliffFace> Faces;
			TileCliffs::CollectFaces(Grid, FIntPoint::ZeroValue, Layout.Size, Faces);
			int32 MaxWall = 0;
			for (const auto& Face : Faces)
			{
				MaxWall = FMath::Max(MaxWall, Face.TopLevel - Face.BottomLevel);
			}
			AddInfo(FString::Printf(TEXT("Piece mode: %d stretched walls, tallest %d levels"), Faces.Num(), MaxWall));
			FString Tops;
			for (const int32 I : Summits)
			{
				const auto Tile = Layout.ToTile(I);
				Tops += FString::Printf(TEXT(" (%d,%d)=%d"), Tile.X, Tile.Y, Tiles[I].Height);
			}
			AddInfo(FString::Printf(TEXT("Seed %d meadow %.2f, prominent summits %d:%s"),
				Seed, Mean, Summits.Num(), *Tops));
			TestTrue(TEXT("Three summits at +40 with 15 levels of prominence"), Summits.Num() >= 3);
			TestTrue(TEXT("Highest summit 60 to 100 above meadow"), Peak - Mean >= 60.0 && Peak - Mean <= 100.0);
			TestTrue(TEXT("Exposed rock above the tree line"), Bare > 0);
			TestTrue(TEXT("Snow only above snow line"), Snow > 0 && !LowSnow);
			TestEqual(TEXT("No lowland snow even at maximum height"), WrongSnow, 0);
			int32 Pines = 0, HighTrees = 0, MeadowTrees = 0;
			int32 AutumnTrees = 0, DryTrees = 0, MeadowEdge = 0;
			for (const auto& Resource : Context.Resources)
			{
				const auto Id = Resource.Type->GetResourceId();
				if (Id != TEXT("Oak") && Id != TEXT("Pine")) continue;
				const int32 I = Layout.ToIndex(Resource.Tile);
				if (Meadow(I)) ++MeadowTrees;
				const auto Top = TileData::GetTopLevel(Tiles[I]);
				if (Top > Range.TreeLine || Top > Map.Blend(I, &FRegionSettings::TreeLine)) ++HighTrees;
				if (Map.Tiles[I].Weight(ERegionId::Autumn) >= 0.9f) ++AutumnTrees;
				if (Map.Primary(I) == ERegionId::Badlands) ++DryTrees;
				if (Map.Primary(I) == ERegionId::Meadow && !Meadow(I)) ++MeadowEdge;
				if (Id == TEXT("Pine") && Tiles[I].Height >= 10) ++Pines;
			}
			TestTrue(TEXT("Pines on the slopes, meadow open, no high trees"), Pines > 0 && !HighTrees && !MeadowTrees);
			TestEqual(TEXT("No trees in the badlands including the dry side of the border"), DryTrees, 0);
			if (Size == 2048)
			{
				TestTrue(TEXT("Autumn has trees"), AutumnTrees > 0);
				TestTrue(TEXT("Trees reach the meadow edge"), MeadowEdge > 0);
				AddInfo(FString::Printf(TEXT("Seed %d autumn trees %d, badlands %d, meadow edge %d"),
					Seed, AutumnTrees, DryTrees, MeadowEdge));
			}
			AddInfo(FString::Printf(TEXT("Pines from level 10: %d, high trees %d, meadow trees %d, snow %d, low %d"),
				Pines, HighTrees, MeadowTrees, Snow, LowSnow));

			const auto Percentile = [&](ERegionId Id, int32 Percent)
			{
				const int32 Region = static_cast<int32>(Id);
				int32 Accumulated = 0;
				for (int32 H = 0; H < UE_ARRAY_COUNT(Histograms[Region]); ++H)
				{
					Accumulated += Histograms[Region][H];
					if (Accumulated * 100 >= CoreCounts[Region] * Percent) return H;
				}
				return Peak;
			};
			const auto RangeOf = [&](ERegionId Id) { return Percentile(Id, 90) - Percentile(Id, 10); };
			const auto& Histogram = Histograms[static_cast<int32>(ERegionId::Mountains)];
			const int32 Spread = RangeOf(ERegionId::Mountains);
			const int32 Median = Percentile(ERegionId::Mountains, 50);
			const auto Difference = static_cast<double>(MountainSum) / MountainTiles
				- static_cast<double>(MeadowSum) / MeadowTiles;
			const int32 Top = Histogram[Peak] + (Peak > 0 ? Histogram[Peak - 1] : 0);
			int32 Foothills = 0;
			for (int32 H = 0; H <= Range.TreeLine; ++H) Foothills += Histogram[H];
			const auto Patches = Measure(Layout, [&](int32 Start, int32 I)
			{
				return Mountain(I) && Tiles[I].Height <= Range.TreeLine
					&& Tiles[I].Height == Tiles[Start].Height;
			});
			const auto Ridges = Measure(Layout, [&](int32, int32 I)
			{
				return Mountain(I) && (Tiles[I].Height >= Median + 3 || Tiles[I].Height >= Peak - 1);
			});
			const auto Rivers = Measure(Layout, [&](int32, int32 I) { return Meadow(I) && IsRiver(Context, I); });
			const auto Lakes = Measure(Layout, [&](int32, int32 I)
			{
				return Mountain(I) && Tiles[I].IsWater() && Context.WaterBody[I] != INDEX_NONE;
			});
			const auto Network = MeasureDrainage(Context);
			AddInfo(FString::Printf(TEXT("Seed %d springs %d, range %d, meadow %d, joins %d, outlets %d, ")
				TEXT("widened %d, broken %d"), Seed, Network.Sources, Network.FromRange, Network.Meadow,
				Network.Junctions, Network.Outlets, Network.Widened, Network.Broken));
			AddInfo(FString::Printf(TEXT("Range to meadow %d, mature rivers %d, missing wider reach %d"),
				Network.RangeToMeadow, Network.LongRivers, Network.Narrow));
			TestTrue(TEXT("Range drains into the meadow"), Network.RangeToMeadow > 0);
			TestTrue(TEXT("Every mature river widens"), Network.LongRivers > 0 && !Network.Narrow);
			TestTrue(TEXT("Separate rivers join"), Network.Sources >= 2 && Network.Junctions >= 1);
			TestTrue(TEXT("Springs in the range and rivers in the meadow"), Network.FromRange && Network.Meadow);
			TestTrue(TEXT("At least one distinct outlet per kilometre of range"), Network.Outlets >= Size / 1024);
			TestEqual(TEXT("Every river connects to an edge or lake"), Network.Broken, 0);
			TestTrue(TEXT("Rivers widen towards their outlets"), Network.Widened > 0);
			TestTrue(TEXT("No uphill flow or water above land"), CheckWaterLevels(Context));
			const auto Mix = MeasureMix(Context);
			TestTrue(TEXT("Saved hillshaded map"), WriteMap(Context, Mix.LargeBodies));
			AddInfo(Mix.Describe(Seed));
			if (Size == 2048)
			{
				const int32 Hills = RangeOf(ERegionId::Autumn);
				const int32 Valley = RangeOf(ERegionId::Meadow);
				AddInfo(FString::Printf(TEXT("Seed %d spreads meadow/pine/autumn/dry %d/%d/%d/%d, ")
					TEXT("core steps %d/%d/%d/%d, autumn streams %d falling %d"), Seed,
					Valley, Spread, Hills, RangeOf(ERegionId::Badlands),
					CoreSteps[0], CoreSteps[1], CoreSteps[2], CoreSteps[3], Mix.AutumnStreams, Mix.FallingStreams));
				TestTrue(TEXT("Autumn spread between meadow and mountains"),
					Hills >= 5 && Hills <= 14 && Hills > Valley && Hills < Spread);
				TestTrue(TEXT("Two independent autumn streams with drops"), Mix.FallingStreams >= 2);
				TestTrue(TEXT("Two to four large lakes in distinct regions"), Mix.Lakes.Count >= 2
					&& Mix.Lakes.Count <= 4 && Mix.LakeRegions >= 2 && Mix.Lakes.Largest <= 15000);
				TestTrue(TEXT("No long dry slivers inside large lakes"), Mix.LongestSliver < 8);
				TArray<double> Elongations;
				for (const int32 Body : Mix.LargeBodies)
				{
					const auto Shore = MeasureShore(Context, Body);
					AddInfo(FString::Printf(TEXT("Seed %d lake %s area %d, tips %d/%d, roughness %.2f, ")
						TEXT("ellipse %.3f, elongation %.3f, cape >= %d, steep %d"),
						Seed, *Layout.ToTile(Body).ToString(), Shore.Area, Shore.Tips, Shore.Shore,
						Shore.Roughness, Shore.Ellipse, Shore.Elongation, Shore.CapeDepth, Shore.Steep));
					Elongations.Add(Shore.Elongation);
					TestEqual(TEXT("No single-neighbour lake tips"), Shore.Tips, 0);
					// The smoothest of the six T-056 shores measured 393.77.
					TestTrue(TEXT("Smooth bends over ten tiles"), Shore.Roughness <= 150.0);
					TestTrue(TEXT("Distinct from the bounding ellipse"), Shore.Ellipse <= 0.90);
					TestTrue(TEXT("A cape at least eight tiles deep"), Shore.CapeDepth >= 8);
					TestEqual(TEXT("Gentle banks for six tiles"), Shore.Steep, 0);
				}
				Elongations.Sort();
				if (Elongations.Num() >= 2)
				{
					TestTrue(TEXT("Large lake axis ratios differ by at least 0.35 on the same map"),
						Elongations.Last() - Elongations[0] >= 0.35);
				}
				TestTrue(TEXT("80 to 200 ponds of 16 to 600 tiles"), Mix.Ponds.Count >= 80
					&& Mix.Ponds.Count <= 200 && Mix.Ponds.Smallest >= 16 && Mix.Ponds.Largest <= 600);
				TestTrue(TEXT("Two to four independent main rivers of at least 900 tiles"), Mix.Mains.Count >= 2
					&& Mix.Mains.Count <= 4 && Mix.Mains.Smallest >= 900 && !Mix.SharedMains);
				TestEqual(TEXT("All main rivers reach large lakes or the edge"), Mix.BadMouths, 0);
				TestTrue(TEXT("Main river from range to meadow"), Mix.Crossings > 0);
				TestTrue(TEXT("Main rivers visibly wider than streams"), !Mix.NarrowMains && !Mix.WideStreams
					&& Mix.MainWidth <= 5 && Mix.StreamWidth <= 2);
				TestTrue(TEXT("20 to 60 streams, each with 120 new tiles"), Mix.Streams.Count >= 20
					&& Mix.Streams.Count <= 60 && Mix.Streams.Smallest >= 120);
				TestTrue(TEXT("Tributaries reach main rivers or large lakes"),
					Mix.Tributaries * 4 >= Mix.Streams.Count);
			}
			const int32 Straight = LongestStraight(Context, Mix.LargeBodies);
			AddInfo(FString::Printf(TEXT("Longest wet run including open lakes %d"), LongestStraight(Context, {})));
			const int32 Teeth = CountRiverTeeth(Context);
			AddInfo(FString::Printf(TEXT("%d seed %d dry teeth in rivers %d"), Size, Seed, Teeth));
			// Joins and tight bends leave a few. The banks of wide rivers used to add 40 or more per 1024 map.
			constexpr int32 MaxTeethPer1024Map = 25;
			TestTrue(TEXT("Few dry teeth in rivers"), Teeth <= MaxTeethPer1024Map * FMath::Square(Size / 1024));
			const auto Density = static_cast<double>(MeadowRivers) / MeadowTiles;
			const auto Reference = static_cast<double>(OffRivers) / Total;
			TArray<int32> Walk;
			const int32 Areas = TileReachability::ComputeWalkRegions(Grid, Walk);

			const auto Small = 100.0 * Patches.SmallTiles / FMath::Max(1, Foothills);
			AddInfo(FString::Printf(TEXT("Seed %d p90-p10 %d, mean gap %.2f, small %.2f%%, top %.2f%%, ridge %d, ")
				TEXT("river %.3f%% (off %.3f%%), span %d, straight %d, lake %d, walk areas %d, farm %s"),
				Seed, Spread, Difference, Small, 100.0 * Top / MountainTiles,
				Ridges.Longest, 100.0 * Density, 100.0 * Reference, Rivers.Longest, Straight, Lakes.Largest, Areas,
				*Context.ChosenFarmSite.ToString()));
			TestTrue(TEXT("Mountain p90 minus p10 at least 5"), Spread >= 5);
			TestTrue(TEXT("Mountain mean at least 3 levels higher"), Difference >= 3.0);
			TestTrue(TEXT("At most 8% of foothills in patches under 30"), Patches.SmallTiles * 100 <= Foothills * 8);
			TestTrue(TEXT("At most 35% in top two levels"), Top * 100 <= MountainTiles * 35);
			TestTrue(TEXT("Ridge spans at least 150 tiles"), Ridges.Longest >= 150);
			TestTrue(TEXT("Meadow river density at least 60% of reference"), Density >= 0.6 * Reference);
			TestTrue(TEXT("Meadow river spans at least 200 tiles"), Rivers.Longest >= 200);
			TestTrue(TEXT("No river path or pond runs straight over 24 tiles"), Straight <= 24);
			TestTrue(TEXT("Mountain lakes at most 400 tiles"), Lakes.Largest <= 400);
			TestEqual(TEXT("All walkable tiles connect"), Areas, 1);
			TestTrue(TEXT("Chosen plot is flat in the meadow core"), CheckFarm(Context));
			FTileFarmSite Farm;
			Farm.Min = Context.ChosenFarmSite;
			Farm.Size = Context.FarmSiteSettings.PlotSize;
			const auto Start = Farm.GetCenter();
			TestTrue(TEXT("Farm start in walkable meadow"), Layout.Contains(Start)
				&& Meadow(Layout.ToIndex(Start)) && TileReachability::IsWalkable(Grid.GetTile(Start)));
		});
	};
	// Linear vertex colours from the same three windows before regional painting.
	CheckMap(1, 1024, 0x2ba998c8);
	CheckMap(1, 2048, 0x735ecfaf);
	CheckMap(2, 1024, 0x68e84dd9);
	CheckMap(2, 2048, 0x938bc776);
	CheckMap(3, 2048, 0x1b51a193);
	CheckMap(4, 2048, 0xbb9dd18e);
	CheckMap(5, 1024, 0x1f7cf79f);
	CheckMap(5, 2048, 0x15f92834);
	CheckMap(6, 2048, 0xdabc5e5e);
}

#endif // WITH_DEV_AUTOMATION_TESTS
