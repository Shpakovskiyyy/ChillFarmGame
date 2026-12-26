// Specs for the town in generation: it takes the place of the village near the farm, its streets are painted and the
// farm's road arrives at its main street.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Generation/TileGenerationContext.h"
#include "Generation/TileGenerationPasses.h"
#include "TileTestUtils.h"

using namespace TileTestUtils;

namespace TownPassSpecPrivate
{
	constexpr int32 MapSide = 320;
	const FIntPoint FarmPlot(24, 150);

	// Open meadow with one road across it, past the farm.
	FTileGrid MakeOpenLand()
	{
		constexpr int32 RoadY = 140;
		FTileGrid Grid(MakeLayout(MapSide, MapSide));
		for (int32 Y = 0; Y < MapSide; ++Y)
		{
			for (int32 X = 0; X < MapSide; ++X)
			{
				Grid.ApplyMutation(FIntPoint(X, Y), FTileMutation().SetType(Y == RoadY ? ETileType::Road : ETileType::Grass)
					.SetBiome(EBiomeType::Plains).SetHeight(2).SetFertility(50));
			}
		}
		return Grid;
	}

	void Run(FTileGenerationContext& Context, bool bInRegions)
	{
		Context.FarmSiteSettings.PlotSize = 12;
		Context.ChosenFarmSite = FarmPlot;
		if (bInRegions) Context.Regions.Tiles.SetNum(Context.GetLayout().NumTiles());
		NewObject<UVillagePass>()->Execute(Context);
		NewObject<UVillageRoadPass>()->Execute(Context);
	}

	bool IsRoad(const FTileGrid& InGrid, const FIntPoint& InTile)
	{
		const auto* Tile = InGrid.FindTile(InTile);
		return Tile && Tile->Type == ETileType::Road;
	}
}


BEGIN_DEFINE_SPEC(FTownPassSpec, "ChillFarmGame.World.TownPass", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FTownPassSpec)

void FTownPassSpec::Define()
{
	using namespace TownPassSpecPrivate;

	It("paints a town and leads the farm's road to its main street", [this]()
	{
		for (int32 Seed = 1; Seed <= 4; ++Seed)
		{
			auto Grid = MakeOpenLand();
			FTileGenerationContext Context(Grid, Seed);
			Run(Context, true);
			const auto& Town = Context.Town;
			const auto Name = FString::Printf(TEXT("Seed %d: "), Seed);
			if (!TestFalse(Name + TEXT("a town"), Town.IsEmpty())) continue;

			for (const auto& Tile : Town.StreetTiles) if (!IsRoad(Grid, Tile)) AddError(Name + TEXT("street not painted at ") + ToTestString(Tile));
			for (const auto& Tile : Town.SquareTiles) if (!IsRoad(Grid, Tile)) AddError(Name + TEXT("square not painted at ") + ToTestString(Tile));
			for (const auto* Tiles : { &Town.GardenTiles, &Town.FenceTiles, &Town.GreenTiles })
			{
				for (const auto& Tile : *Tiles) if (IsRoad(Grid, Tile)) AddError(Name + TEXT("road over the town at ") + ToTestString(Tile));
			}
			for (const auto& Building : Town.Buildings)
			{
				for (int32 Y = Building.NW.Y; Y <= Building.GetMax().Y; ++Y)
				{
					// The well and the stalls stand on the square.
					for (int32 X = Building.NW.X; X <= Building.GetMax().X; ++X)
					{
						const FIntPoint Tile(X, Y);
						if (IsRoad(Grid, Tile) && !Town.SquareTiles.Contains(Tile)) AddError(Name + TEXT("road under a building at ") + ToTestString(Tile));
					}
				}
			}

			TSet<FIntPoint> Seen;
			TArray<FIntPoint> Queue;
			const auto Plot = Context.FindHomePlot();
			for (int32 Y = Plot->Min.Y - 1; Y <= Plot->GetMax().Y + 1; ++Y)
			{
				for (int32 X = Plot->Min.X - 1; X <= Plot->GetMax().X + 1; ++X) if (IsRoad(Grid, FIntPoint(X, Y))) Queue.Add(FIntPoint(X, Y));
			}
			Seen.Append(Queue);
			for (int32 Head = 0; Head < Queue.Num(); ++Head)
			{
				for (const auto& Offset : FTileGrid::GetCardinalOffsets())
				{
					const auto Next = Queue[Head] + Offset;
					if (!IsRoad(Grid, Next) || Seen.Contains(Next)) continue;
					Seen.Add(Next);
					Queue.Add(Next);
				}
			}
			TestTrue(Name + TEXT("a road from the farm"), Seen.Contains(Town.Entry));
		}
	});

	It("keeps the other villages away from it and has one fewer of them", [this]()
	{
		auto WithTown = MakeOpenLand();
		FTileGenerationContext Context(WithTown, 1);
		Run(Context, true);
		auto Without = MakeOpenLand();
		FTileGenerationContext Old(Without, 1);
		Run(Old, false);
		if (!TestFalse(TEXT("A town"), Context.Town.IsEmpty())) return;
		TestTrue(TEXT("No town without regions"), Old.Town.IsEmpty());
		TestEq(*this, TEXT("Villages"), Context.Villages.Num(), Old.Villages.Num() - 1);
		const int32 Spacing = FVillageSettings().MinSpacing;
		for (const auto& Village : Context.Villages) TestTrue(TEXT("Apart"), (Village - Context.Town.Centre).SizeSquared() >= Spacing * Spacing);
	});

	It("falls back to the old village where there is no room", [this]()
	{
		// Every tile is nearer to the farm than a town may be.
		constexpr int32 SmallSide = 64;
		FTileGrid Grid(MakeLayout(SmallSide, SmallSide));
		for (int32 Y = 0; Y < SmallSide; ++Y)
		{
			for (int32 X = 0; X < SmallSide; ++X)
			{
				Grid.ApplyMutation(FIntPoint(X, Y), FTileMutation().SetType(Y == SmallSide / 2 ? ETileType::Road : ETileType::Grass)
					.SetBiome(EBiomeType::Plains).SetHeight(2).SetFertility(50));
			}
		}
		FTileGenerationContext Context(Grid, 1);
		Context.FarmSiteSettings.PlotSize = 12;
		Context.ChosenFarmSite = FIntPoint(6, 6);
		Context.Regions.Tiles.SetNum(SmallSide * SmallSide);
		NewObject<UVillagePass>()->Execute(Context);
		TestTrue(TEXT("No town"), Context.Town.IsEmpty());
		TestFalse(TEXT("A village"), Context.Villages.IsEmpty());
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
