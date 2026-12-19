// The passes that work with farm sites: Roads (joins the best sites and the map edge) and Farm Sites
// (finds and checks the sites of the finished map). Declared in TileGenerationPasses.h.

#include "Generation/TileGenerationPasses.h"

#include "Generation/ParallelTiles.h"
#include "Generation/TileGenerationContext.h"
#include "RoadWidth.h"
#include "TileFarmSites.h"
#include "TileReachability.h"

#include "Algo/Reverse.h"

DEFINE_LOG_CATEGORY_STATIC(LogTileFarmSites, Log, All);


namespace
{
	// Cheapest paths over a cost field with A*. Reused for every road of a pass, so the large per-tile
	// arrays are allocated once and only the tiles a search touched are reset.
	class FRoadSearch
	{
	public:
		FRoadSearch(const FTileGrid& InGrid, TConstArrayView<float> InCosts)
			: Grid(InGrid)
			, Layout(InGrid.GetLayout())
			, Costs(InCosts)
		{
			Best.Init(MAX_flt, Layout.NumTiles());
			Parent.Init(INDEX_NONE, Layout.NumTiles());
		}

		// The path from one of the sources to the first goal reached, source first. Empty when no goal
		// can be reached. InHeuristic must never be more than the real remaining cost.
		template <typename IsGoalType, typename HeuristicType>
		TArray<int32> Find(TConstArrayView<int32> InSources, IsGoalType&& IsGoal, HeuristicType&& Heuristic)
		{
			Reset();
			Open.Reset();
			for (const int32 Source : InSources)
			{
				if (Best[Source] == 0.f) continue;
				Visit(Source, 0.f, INDEX_NONE);
				Push(Source, 0.f, Heuristic(Source));
			}

			while (!Open.IsEmpty())
			{
				FOpenNode Node;
				Open.HeapPop(Node, FOpenNode::FLess(), EAllowShrinking::No);
				if (Node.Cost > Best[Node.Index]) continue;
				if (IsGoal(Node.Index)) return Trace(Node.Index);

				const auto Tile = Layout.ToTile(Node.Index);
				const auto& From = Grid.GetTiles()[Node.Index];
				for (const auto& Offset : FTileGrid::GetCardinalOffsets())
				{
					const auto Next = Tile + Offset;
					if (!Layout.Contains(Next)) continue;
					const int32 NextIndex = Layout.ToIndex(Next);
					if (Costs[NextIndex] < 0.f || !TileReachability::CanStep(From, Grid.GetTiles()[NextIndex], Offset))
					{
						continue;
					}

					const auto NextCost = Node.Cost + Costs[NextIndex];
					if (NextCost >= Best[NextIndex]) continue;
					Visit(NextIndex, NextCost, Node.Index);
					Push(NextIndex, NextCost, NextCost + Heuristic(NextIndex));
				}
			}
			return TArray<int32>();
		}

	private:
		struct FOpenNode
		{
			float Estimate;
			float Cost;
			int32 Index;

			// Lowest estimate first; on a tie the node further along, which keeps paths straight.
			struct FLess
			{
				bool operator()(const FOpenNode& A, const FOpenNode& B) const
				{
					return A.Estimate != B.Estimate ? A.Estimate < B.Estimate : (A.Cost != B.Cost ? A.Cost > B.Cost : A.Index < B.Index);
				}
			};
		};

		void Visit(int32 InIndex, float InCost, int32 InParent)
		{
			if (Best[InIndex] == MAX_flt) Touched.Add(InIndex);
			Best[InIndex] = InCost;
			Parent[InIndex] = InParent;
		}

		void Push(int32 InIndex, float InCost, float InEstimate)
		{
			Open.HeapPush({ InEstimate, InCost, InIndex }, FOpenNode::FLess());
		}

		TArray<int32> Trace(int32 InGoal) const
		{
			TArray<int32> Path;
			for (int32 Index = InGoal; Index != INDEX_NONE; Index = Parent[Index]) Path.Add(Index);
			Algo::Reverse(Path);
			return Path;
		}

		void Reset()
		{
			for (const int32 Index : Touched)
			{
				Best[Index] = MAX_flt;
				Parent[Index] = INDEX_NONE;
			}
			Touched.Reset();
		}

		const FTileGrid& Grid;
		const FTileGridLayout& Layout;
		TConstArrayView<float> Costs;

		TArray<float> Best;
		TArray<int32> Parent;
		TArray<int32> Touched;
		TArray<FOpenNode> Open;
	};

	// True when the tile may join the band: a kept road tile touches it, and every kept road tile that
	// touches it can be stepped to. The Costs field carries no height or slope, so without this a widened
	// band would stand across a cliff face; requiring at least one road neighbour also drops islands,
	// since Widen makes tiles like (+1,+1) whose only neighbours are other widened tiles. CanStep is
	// symmetric, so one direction covers both.
	bool CanJoinRoadBand(const FTileGrid& InGrid, const FTileGridLayout& InLayout, int32 InIndex, const TSet<int32>& InKeptRoads)
	{
		const auto From = InLayout.ToTile(InIndex);
		bool bAny = false;
		for (const auto& Offset : FTileGrid::GetCardinalOffsets())
		{
			const auto To = From + Offset;
			if (!InLayout.Contains(To)) continue;
			const int32 ToIndex = InLayout.ToIndex(To);
			if (!InKeptRoads.Contains(ToIndex)) continue;
			bAny = true;
			if (!TileReachability::CanStep(InGrid.GetTiles()[InIndex], InGrid.GetTiles()[ToIndex], Offset)) return false;
		}
		return bAny;
	}
}


/* Roads */

float URoadPass::GetStepCost(const FTileData& InTile) const
{
	if (!TileReachability::IsWalkable(InTile) || InTile.HasFlag(ETileFlags::Occupied)) return -1.f;

	const auto* Type = TypeCost.Find(InTile.Type);
	const auto* Biome = BiomeCost.Find(InTile.Biome);
	constexpr float MinRoadCostFactor = 0.1f;
	auto Cost = FMath::Max(MinRoadCostFactor, Type ? *Type : 1.f)
		* FMath::Max(MinRoadCostFactor, Biome ? *Biome : 1.f);
	if (InTile.IsSlope()) Cost += FMath::Max(0.f, SlopeCost);
	return Cost;
}

void URoadPass::Execute(FTileGenerationContext& Context) const
{
	const auto& Grid = Context.Grid;
	const auto& Layout = Context.GetLayout();
	const int32 NumTiles = Layout.NumTiles();
	if (NumTiles == 0 || NumConnectedSites <= 0) return;

	const auto SiteMap = TileFarmSites::FindSites(Grid, Context.FarmSiteSettings);
	const int32 NumAnchors = FMath::Min(NumConnectedSites, SiteMap.Sites.Num());
	if (NumAnchors == 0) return;

	// The cost of stepping onto every tile. Tiles next to water are left out so shores stay sand,
	// the plots of the connected sites so roads end beside them, not on them.
	TArray<float> Costs;
	Costs.SetNumUninitialized(NumTiles);
	ParallelTiles::ForEach(TEXT("RoadCosts"), Layout, [&](int32 Index)
	{
		const auto Tile = Layout.ToTile(Index);
		Costs[Index] = Grid.HasNeighborOfType(Tile, ETileType::Water) ? -1.f : GetStepCost(Grid.GetTiles()[Index]);
	});
	for (int32 SiteIndex = 0; SiteIndex < SiteMap.Sites.Num(); ++SiteIndex)
	{
		const auto& Site = SiteMap.Sites[SiteIndex];
		for (int32 Y = Site.Min.Y; Y <= Site.GetMax().Y; ++Y)
		{
			for (int32 X = Site.Min.X; X <= Site.GetMax().X; ++X)
			{
				auto& Cost = Costs[Layout.ToIndex(FIntPoint(X, Y))];
				if (Cost < 0.f) continue;
				Cost = SiteIndex < NumAnchors ? -1.f : Cost * SitePlotCostScale;
			}
		}
	}

	auto MinCost = MAX_flt;
	for (const auto Cost : Costs)
	{
		if (Cost >= 0.f) MinCost = FMath::Min(MinCost, Cost);
	}
	if (MinCost == MAX_flt) return;

	// Areas a road can move within. A search between two different areas would visit every tile it
	// can reach and still fail, so it is not started.
	TArray<int32> Areas;
	Areas.Init(INDEX_NONE, NumTiles);
	TArray<bool> AreaTouchesEdge;
	{
		TArray<int32> Queue;
		for (int32 Start = 0; Start < NumTiles; ++Start)
		{
			if (Areas[Start] != INDEX_NONE || Costs[Start] < 0.f) continue;
			const int32 Area = AreaTouchesEdge.Add(false);
			Areas[Start] = Area;
			Queue.Reset();
			Queue.Add(Start);
			for (int32 Head = 0; Head < Queue.Num(); ++Head)
			{
				const auto Tile = Layout.ToTile(Queue[Head]);
				if (Tile.X == 0 || Tile.Y == 0 || Tile.X == Layout.Size.X - 1 || Tile.Y == Layout.Size.Y - 1)
				{
					AreaTouchesEdge[Area] = true;
				}
				for (const auto& Offset : FTileGrid::GetCardinalOffsets())
				{
					const auto Next = Tile + Offset;
					if (!Layout.Contains(Next)) continue;
					const int32 NextIndex = Layout.ToIndex(Next);
					if (Areas[NextIndex] != INDEX_NONE || Costs[NextIndex] < 0.f) continue;
					if (!TileReachability::CanStep(Grid.GetTiles()[Queue[Head]], Grid.GetTiles()[NextIndex], Offset))
					{
						continue;
					}
					Areas[NextIndex] = Area;
					Queue.Add(NextIndex);
				}
			}
		}
	}

	FRoadSearch Search(Grid, Costs);
	TArray<int32> Network;
	TArray<bool> InNetwork;
	InNetwork.Init(false, NumTiles);
	TArray<bool> NetworkAreas;
	NetworkAreas.Init(false, AreaTouchesEdge.Num());
	const auto AddToNetwork = [&](int32 InIndex)
	{
		if (InNetwork[InIndex]) return;
		InNetwork[InIndex] = true;
		Network.Add(InIndex);
		NetworkAreas[Areas[InIndex]] = true;
	};

	TArray<bool> IsGoal;
	IsGoal.Init(false, NumTiles);
	TArray<int32> Ring;
	for (int32 SiteIndex = 0; SiteIndex < NumAnchors; ++SiteIndex)
	{
		const auto& Site = SiteMap.Sites[SiteIndex];
		const auto Max = Site.GetMax();

		// The tiles around the plot a road can end on: open to roads, and a step away from the plot.
		Ring.Reset();
		for (int32 Y = Site.Min.Y - 1; Y <= Max.Y + 1; ++Y)
		{
			for (int32 X = Site.Min.X - 1; X <= Max.X + 1; ++X)
			{
				const auto Tile = FIntPoint(X, Y);
				const auto bOnRing = X == Site.Min.X - 1 || X == Max.X + 1 || Y == Site.Min.Y - 1 || Y == Max.Y + 1;
				const auto bCorner = (X == Site.Min.X - 1 || X == Max.X + 1) && (Y == Site.Min.Y - 1 || Y == Max.Y + 1);
				if (!bOnRing || bCorner || !Layout.Contains(Tile)) continue;

				const int32 Index = Layout.ToIndex(Tile);
				if (Costs[Index] < 0.f) continue;
				const auto Inside = FIntPoint(FMath::Clamp(X, Site.Min.X, Max.X), FMath::Clamp(Y, Site.Min.Y, Max.Y));
				if (!TileReachability::CanStep(Grid.GetTile(Tile), Grid.GetTile(Inside), Inside - Tile)) continue;
				Ring.Add(Index);
			}
		}
		if (Ring.IsEmpty()) continue;

		auto bReachesNetwork = false;
		auto bReachesEdge = false;
		for (const int32 Index : Ring)
		{
			bReachesNetwork |= NetworkAreas[Areas[Index]];
			bReachesEdge |= AreaTouchesEdge[Areas[Index]];
		}

		TArray<int32> Path;
		FName Reason = NAME_None;
		if (bReachesNetwork)
		{
			for (const int32 Index : Ring) IsGoal[Index] = true;
			Path = Search.Find(Network,
				[&IsGoal](int32 Index) { return IsGoal[Index]; },
				[&Layout, &Site, &Max, MinCost](int32 Index)
				{
					// Steps to the nearest tile around the plot: one less than to the plot itself.
					const auto Tile = Layout.ToTile(Index);
					const int32 DX = FMath::Max3(Site.Min.X - Tile.X, 0, Tile.X - Max.X);
					const int32 DY = FMath::Max3(Site.Min.Y - Tile.Y, 0, Tile.Y - Max.Y);
					return FMath::Max(0, DX + DY - 1) * MinCost;
				});
			for (const int32 Index : Ring) IsGoal[Index] = false;
			Reason = TEXT("Road to a farm site");
		}
		if (Path.IsEmpty() && bRoadToMapEdge && bReachesEdge)
		{
			Path = Search.Find(Ring,
				[&Layout](int32 Index)
				{
					const auto Tile = Layout.ToTile(Index);
					return Tile.X == 0 || Tile.Y == 0 || Tile.X == Layout.Size.X - 1 || Tile.Y == Layout.Size.Y - 1;
				},
				[&Layout, MinCost](int32 Index)
				{
					const auto Tile = Layout.ToTile(Index);
					return FMath::Min(FMath::Min(Tile.X, Tile.Y), FMath::Min(Layout.Size.X - 1 - Tile.X, Layout.Size.Y - 1 - Tile.Y)) * MinCost;
				});
			Reason = TEXT("Road to the map edge");
		}

		// The path becomes a band MainRoadWidth tiles wide. Costs already says no to water-neighbours,
		// unwalkable, occupied tiles and the connected sites' plots; a widened tile still needs a CanStep
		// link to the band, because Costs carries no height or slope.
		TArray<FIntPoint> PathTiles;
		PathTiles.Reserve(Path.Num());
		for (const int32 Index : Path) PathTiles.Add(Layout.ToTile(Index));
		const TSet<FIntPoint> Wide = RoadWidth::Widen(PathTiles, MainRoadWidth, Layout.Size);

		TArray<int32> WideIndices;
		WideIndices.Reserve(Wide.Num());
		for (const FIntPoint& Tile : Wide) WideIndices.Add(Layout.ToIndex(Tile));
		// TSet order is unspecified; mutation order is change history and save content, so sort it.
		WideIndices.Sort();

		// The path is a road in any case: the search only emitted tiles with Costs >= 0 and CanStep links.
		TSet<int32> KeptRoads;
		for (const int32 Index : Path) KeptRoads.Add(Index);

		TArray<int32> Apply;
		Apply.Append(Path);
		for (const int32 Index : WideIndices)
		{
			if (KeptRoads.Contains(Index)) continue;
			if (Costs[Index] < 0.f) continue;
			if (!CanJoinRoadBand(Grid, Layout, Index, KeptRoads)) continue;
			KeptRoads.Add(Index);
			Apply.Add(Index);
		}

		for (const int32 Index : Apply)
		{
			Context.Mutate(Layout.ToTile(Index), FTileMutation().SetType(ETileType::Road).SetFertility(0), Reason);
			AddToNetwork(Index);
		}

		// Later roads may also end beside this plot: it is part of the network now, with or without a road.
		for (const int32 Index : Ring) AddToNetwork(Index);
	}
}


/* Farm sites */

void UFarmSitePass::Execute(FTileGenerationContext& Context) const
{
	auto SiteMap = TileFarmSites::FindSites(Context.Grid, Context.FarmSiteSettings);
	const int32 NumGood = SiteMap.CountGood(Context.FarmSiteSettings);
	Context.FarmSites = MoveTemp(SiteMap.Sites);

	if (NumGood < MinGoodSites)
	{
		UE_LOG(LogTileFarmSites, Warning, TEXT("Seed %d: only %d good farm sites (score %d or more), ")
			TEXT("fewer than the %d a map should have. %d sites in all"),
			Context.Seed, NumGood, Context.FarmSiteSettings.GoodScore, MinGoodSites, Context.FarmSites.Num());
	}

	if (!Context.Regions.Profiles.ContainsByPredicate([](const FRegionSettings& Profile)
	{
		return Profile.bPreferFarm;
	})) return;

	const auto IsPreferredPlot = [&Context, this](const FIntPoint& Min)
	{
		const int32 Size = FMath::Max(FTileGenerationContext::MinFarmPlotSideTiles, Context.FarmSiteSettings.PlotSize);
		const auto* First = Context.Grid.FindTile(Min);
		if (!First || !Context.Grid.Contains(Min + FIntPoint(Size - 1, Size - 1))) return false;
		for (int32 Y = Min.Y; Y < Min.Y + Size; ++Y)
		{
			for (int32 X = Min.X; X < Min.X + Size; ++X)
			{
				const auto Tile = FIntPoint(X, Y);
				const auto& Data = Context.Grid.GetTile(Tile);
				const int32 Index = Context.ToIndex(Tile);
				if (Context.Regions.Blend(Index, &FRegionSettings::bPreferFarm) < MinFarmWeight) return false;
				if (!TileFarmSites::IsFlatLand(Data) || Data.Height != First->Height) return false;
			}
		}
		return true;
	};

	if (IsPreferredPlot(Context.ChosenFarmSite)) return;
	Context.ChosenFarmSite = FIntPoint::NoneValue;
	for (const auto& Site : Context.FarmSites)
	{
		if (!IsPreferredPlot(Site.Min)) continue;
		Context.ChosenFarmSite = Site.Min;
		return;
	}
}
