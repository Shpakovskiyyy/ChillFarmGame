#include "TileTerrainStats.h"

#include "TileGrid.h"
#include "TileReachability.h"
#include "TileFarmSites.h"


FTileTerrainStats TileTerrainStats::Compute(const FTileGrid& InGrid, int32 InPlotSize)
{
	FTileTerrainStats Stats;
	const FTileGridLayout& Layout = InGrid.GetLayout();
	const int32 NumTiles = Layout.NumTiles();
	if (NumTiles == 0) return Stats;

	// The base ground: the lowest level any land is on.
	int32 BaseLevel = MAX_int32;
	for (const FTileData& Tile : InGrid.GetTiles())
	{
		if (TileReachability::IsWalkable(Tile)) BaseLevel = FMath::Min<int32>(BaseLevel, Tile.Height);
	}

	// Counts and cliffs. Each pair of neighbours is looked at once, from the left or upper tile.
	for (int32 Index = 0; Index < NumTiles; ++Index)
	{
		const FIntPoint Tile = Layout.ToTile(Index);
		const FTileData& Data = InGrid.GetTile(Tile);
		if (!TileReachability::IsWalkable(Data)) continue;

		++Stats.LandTiles;
		if (!Data.IsSlope()) ++Stats.FlatTiles;
		if (Data.Height > BaseLevel) ++Stats.RaisedTiles;

		for (const FIntPoint& Offset : { FIntPoint(1, 0), FIntPoint(0, 1) })
		{
			const FTileData* Next = InGrid.FindTile(Tile + Offset);
			if (Next && TileReachability::IsWalkable(*Next) && !TileReachability::CanStep(Data, *Next, Offset)) ++Stats.CliffEdges;
		}
	}

	// Flat areas and the largest square in each (shared with the farm site search).
	TArray<int32> Areas;
	Stats.FlatAreas = TileFarmSites::ComputeFlatAreas(InGrid, Areas);
	TArray<int32> Squares;
	TileFarmSites::ComputeFlatSquares(Layout, Areas, Squares);
	TArray<int32> AreaSquare;
	AreaSquare.Init(0, Stats.FlatAreas);
	for (int32 Index = 0; Index < NumTiles; ++Index)
	{
		if (Areas[Index] != INDEX_NONE) AreaSquare[Areas[Index]] = FMath::Max(AreaSquare[Areas[Index]], Squares[Index]);
	}
	for (const int32 Size : AreaSquare)
	{
		Stats.LargestFlatSquare = FMath::Max(Stats.LargestFlatSquare, Size);
		if (Size >= InPlotSize) ++Stats.FarmSites;
	}

	// Plots: a square of the plot size whose south-east corner has a large enough square ending there
	// lies inside one flat area; take it when none of its tiles is taken yet.
	if (InPlotSize > 0)
	{
		TArray<bool> Taken;
		Taken.Init(false, NumTiles);
		for (int32 Y = InPlotSize - 1; Y < Layout.Size.Y; ++Y)
		{
			for (int32 X = InPlotSize - 1; X < Layout.Size.X; ++X)
			{
				if (Squares[Layout.ToIndex(FIntPoint(X, Y))] < InPlotSize) continue;

				bool bFree = true;
				for (int32 PY = Y - InPlotSize + 1; PY <= Y && bFree; ++PY)
				{
					for (int32 PX = X - InPlotSize + 1; PX <= X && bFree; ++PX)
					{
						bFree = !Taken[Layout.ToIndex(FIntPoint(PX, PY))];
					}
				}
				if (!bFree) continue;

				for (int32 PY = Y - InPlotSize + 1; PY <= Y; ++PY)
				{
					for (int32 PX = X - InPlotSize + 1; PX <= X; ++PX)
					{
						Taken[Layout.ToIndex(FIntPoint(PX, PY))] = true;
					}
				}
				++Stats.FarmPlots;
			}
		}
	}

	// Distance to the edge of the flat area: breadth-first from the border tiles inwards.
	TArray<int32> Distances;
	Distances.Init(0, NumTiles);
	TArray<int32> Queue;
	for (int32 Index = 0; Index < NumTiles; ++Index)
	{
		if (Areas[Index] == INDEX_NONE) continue;
		const FIntPoint Tile = Layout.ToTile(Index);
		for (const FIntPoint& Offset : FTileGrid::GetCardinalOffsets())
		{
			const FIntPoint Next = Tile + Offset;
			if (!Layout.Contains(Next) || Areas[Layout.ToIndex(Next)] != Areas[Index])
			{
				Distances[Index] = 1;
				Queue.Add(Index);
				break;
			}
		}
	}
	for (int32 Head = 0; Head < Queue.Num(); ++Head)
	{
		const FIntPoint Tile = Layout.ToTile(Queue[Head]);
		const int32 Distance = Distances[Queue[Head]];
		for (const FIntPoint& Offset : FTileGrid::GetCardinalOffsets())
		{
			const FIntPoint Next = Tile + Offset;
			if (!Layout.Contains(Next)) continue;
			const int32 NextIndex = Layout.ToIndex(Next);
			if (Areas[NextIndex] == INDEX_NONE || Distances[NextIndex] != 0) continue;
			Distances[NextIndex] = Distance + 1;
			Queue.Add(NextIndex);
		}
	}

	int64 DistanceSum = 0;
	int32 AreaTiles = 0;
	for (int32 Index = 0; Index < NumTiles; ++Index)
	{
		if (Areas[Index] == INDEX_NONE) continue;
		DistanceSum += Distances[Index];
		++AreaTiles;
	}
	Stats.MeanEdgeDistance = AreaTiles > 0 ? static_cast<float>(DistanceSum) / AreaTiles : 0.f;
	return Stats;
}
