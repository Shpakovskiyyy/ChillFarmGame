#include "TileFarmSites.h"

#include "TileAlgorithms.h"
#include "TileGrid.h"
#include "TileReachability.h"

#include "Async/ParallelFor.h"

#include <atomic>


int32 FTileFarmSiteMap::CountGood(const FFarmSiteSettings& InSettings) const
{
	int32 Count = 0;
	for (const auto& Site : Sites) Count += Site.IsGood(InSettings) ? 1 : 0;
	return Count;
}

const FTileFarmSite* FTileFarmSiteMap::FindSiteAt(const FIntPoint& InTile) const
{
	return Sites.FindByPredicate([&InTile](const FTileFarmSite& Site) { return Site.Contains(InTile); });
}


void TileFarmSites::ComputeDistanceField(const FTileGrid& InGrid, TFunctionRef<bool(const FTileData&)> InIsSource, TArray<int32>& OutDistances)
{
	const auto& Layout = InGrid.GetLayout();
	const int32 NumTiles = Layout.NumTiles();
	OutDistances.Init(INDEX_NONE, NumTiles);
	if (NumTiles == 0) return;

	// Nothing blocks the steps, so they split into steps along the row and steps between rows: first
	// the nearest source in each tile's own row, then the best row to come from.
	const int32 Width = Layout.Size.X;
	const int32 Height = Layout.Size.Y;
	const int32 Far = Width + Height;
	const auto Tiles = InGrid.GetTiles();
	std::atomic<bool> bAnySource = false;
	ParallelFor(TEXT("DistanceRows"), Height, TileAlgorithms::MinParallelRows, [&](int32 Y)
	{
		auto* Row = &OutDistances[Y * Width];
		int32 Steps = Far;
		for (int32 X = 0; X < Width; ++X)
		{
			Steps = InIsSource(Tiles[Y * Width + X]) ? 0 : FMath::Min(Steps + 1, Far);
			Row[X] = Steps;
		}
		if (Steps < Far) bAnySource = true;
		for (int32 X = Width - 2; X >= 0; --X) Row[X] = FMath::Min(Row[X], Row[X + 1] + 1);
	});
	if (!bAnySource)
	{
		OutDistances.Init(INDEX_NONE, NumTiles);
		return;
	}

	const auto RelaxRow = [&OutDistances, Width](int32 Y, int32 FromY)
	{
		auto* Row = &OutDistances[Y * Width];
		const auto* From = &OutDistances[FromY * Width];
		for (int32 X = 0; X < Width; ++X) Row[X] = FMath::Min(Row[X], From[X] + 1);
	};
	for (int32 Y = 1; Y < Height; ++Y) RelaxRow(Y, Y - 1);
	for (int32 Y = Height - 2; Y >= 0; --Y) RelaxRow(Y, Y + 1);
}

bool TileFarmSites::IsFlatLand(const FTileData& InTile)
{
	return TileReachability::IsWalkable(InTile) && !InTile.IsSlope() && InTile.Type != ETileType::Road;
}

int32 TileFarmSites::ComputeFlatAreas(const FTileGrid& InGrid, TArray<int32>& OutAreas, TArray<int32>* OutAreaSizes)
{
	const auto& Layout = InGrid.GetLayout();
	const int32 NumTiles = Layout.NumTiles();
	OutAreas.Init(INDEX_NONE, NumTiles);
	if (OutAreaSizes) OutAreaSizes->Reset();

	int32 NumAreas = 0;
	TArray<int32> Queue;
	for (int32 Start = 0; Start < NumTiles; ++Start)
	{
		if (OutAreas[Start] != INDEX_NONE || !IsFlatLand(InGrid.GetTiles()[Start])) continue;

		const int32 Area = NumAreas++;
		const uint8 Level = InGrid.GetTiles()[Start].Height;
		OutAreas[Start] = Area;
		Queue.Reset();
		Queue.Add(Start);
		for (int32 Head = 0; Head < Queue.Num(); ++Head)
		{
			const auto Tile = Layout.ToTile(Queue[Head]);
			for (const auto& Offset : FTileGrid::GetCardinalOffsets())
			{
				const auto Next = Tile + Offset;
				if (!Layout.Contains(Next)) continue;
				const int32 NextIndex = Layout.ToIndex(Next);
				const auto& NextData = InGrid.GetTiles()[NextIndex];
				if (OutAreas[NextIndex] != INDEX_NONE || !IsFlatLand(NextData) || NextData.Height != Level) continue;
				OutAreas[NextIndex] = Area;
				Queue.Add(NextIndex);
			}
		}
		if (OutAreaSizes) OutAreaSizes->Add(Queue.Num());
	}
	return NumAreas;
}

void TileFarmSites::ComputeFlatSquares(const FTileGridLayout& InLayout, TConstArrayView<int32> InAreas, TArray<int32>& OutSquares)
{
	// The classic "largest square ending here" table. A square only grows while its left, upper and
	// upper-left neighbours are in the same flat area.
	OutSquares.Init(0, InLayout.NumTiles());
	for (int32 Y = 0; Y < InLayout.Size.Y; ++Y)
	{
		for (int32 X = 0; X < InLayout.Size.X; ++X)
		{
			const int32 Index = InLayout.ToIndex(FIntPoint(X, Y));
			const int32 Area = InAreas[Index];
			if (Area == INDEX_NONE) continue;

			int32 Size = 1;
			if (X > 0 && Y > 0)
			{
				const int32 Left = Index - 1;
				const int32 Up = Index - InLayout.Size.X;
				const int32 UpLeft = Up - 1;
				if (InAreas[Left] == Area && InAreas[Up] == Area && InAreas[UpLeft] == Area)
				{
					Size = FMath::Min3(OutSquares[Left], OutSquares[Up], OutSquares[UpLeft]) + 1;
				}
			}
			OutSquares[Index] = Size;
		}
	}
}

float TileFarmSites::DistanceScore(int32 InDistance, int32 InNear, int32 InFar)
{
	if (InDistance == INDEX_NONE || InDistance >= InFar) return 0.f;
	if (InDistance <= InNear) return 1.f;
	return 1.f - static_cast<float>(InDistance - InNear) / static_cast<float>(FMath::Max(1, InFar - InNear));
}

FTileFarmSiteMap TileFarmSites::FindSites(const FTileGrid& InGrid, const FFarmSiteSettings& InSettings)
{
	FTileFarmSiteMap Result;
	const auto& Layout = InGrid.GetLayout();
	const int32 NumTiles = Layout.NumTiles();
	if (NumTiles == 0) return Result;

	ComputeDistanceField(InGrid, [](const FTileData& Tile) { return Tile.IsWater(); }, Result.WaterDistance);
	ComputeDistanceField(InGrid, [](const FTileData& Tile) { return Tile.Type == ETileType::Road; }, Result.RoadDistance);

	const int32 PlotSize = FMath::Max(2, InSettings.PlotSize);
	if (PlotSize > Layout.Size.X || PlotSize > Layout.Size.Y) return Result;

	TArray<int32> Areas;
	TArray<int32> AreaSizes;
	ComputeFlatAreas(InGrid, Areas, &AreaSizes);
	TArray<int32> Squares;
	ComputeFlatSquares(Layout, Areas, Squares);

	// Summed fertility over every rectangle from (0, 0): any plot's total in four reads.
	const int32 Stride = Layout.Size.X + 1;
	TArray<int64> FertilitySums;
	FertilitySums.Init(0, Stride * (Layout.Size.Y + 1));
	for (int32 Y = 0; Y < Layout.Size.Y; ++Y)
	{
		for (int32 X = 0; X < Layout.Size.X; ++X)
		{
			FertilitySums[(Y + 1) * Stride + X + 1] = InGrid.GetTiles()[Layout.ToIndex(FIntPoint(X, Y))].Fertility
				+ FertilitySums[Y * Stride + X + 1] + FertilitySums[(Y + 1) * Stride + X] - FertilitySums[Y * Stride + X];
		}
	}

	const auto WeightSum = InSettings.FertilityWeight + InSettings.WaterWeight + InSettings.RoadWeight + InSettings.RoomWeight;
	const auto RoomTiles = FMath::Max(1.f, InSettings.RoomPlots * PlotSize * PlotSize);

	// Distance from the plot's edge: the nearest tile of a square to anything outside it is on its border.
	const auto BorderDistance = [&Layout, PlotSize](const TArray<int32>& Field, const FIntPoint& Min)
	{
		int32 Best = INDEX_NONE;
		const auto Visit = [&](int32 X, int32 Y)
		{
			const int32 Value = Field[Layout.ToIndex(FIntPoint(X, Y))];
			if (Value != INDEX_NONE && (Best == INDEX_NONE || Value < Best)) Best = Value;
		};
		const int32 MaxX = Min.X + PlotSize - 1;
		const int32 MaxY = Min.Y + PlotSize - 1;
		for (int32 I = 0; I < PlotSize; ++I)
		{
			Visit(Min.X + I, Min.Y);
			Visit(Min.X + I, MaxY);
			Visit(Min.X, Min.Y + I);
			Visit(MaxX, Min.Y + I);
		}
		return Best;
	};

	struct FCandidate
	{
		float Score;
		int32 Order;
		FTileFarmSite Site;
	};
	TArray<FCandidate> Candidates;

	const int32 Step = FMath::Max(1, InSettings.CandidateStep);
	for (int32 MinY = 0; MinY + PlotSize <= Layout.Size.Y; MinY += Step)
	{
		for (int32 MinX = 0; MinX + PlotSize <= Layout.Size.X; MinX += Step)
		{
			const auto Max = FIntPoint(MinX + PlotSize - 1, MinY + PlotSize - 1);
			const int32 MaxIndex = Layout.ToIndex(Max);
			if (Squares[MaxIndex] < PlotSize) continue;

			FTileFarmSite Site;
			Site.Min = FIntPoint(MinX, MinY);
			Site.Size = PlotSize;
			Site.Level = InGrid.GetTiles()[MaxIndex].Height;
			Site.AreaTiles = AreaSizes[Areas[MaxIndex]];

			const int64 FertilityTotal = FertilitySums[(Max.Y + 1) * Stride + Max.X + 1] - FertilitySums[MinY * Stride + Max.X + 1]
				- FertilitySums[(Max.Y + 1) * Stride + MinX] + FertilitySums[MinY * Stride + MinX];
			Site.Fertility = static_cast<float>(FertilityTotal) / (PlotSize * PlotSize);
			Site.WaterDistance = BorderDistance(Result.WaterDistance, Site.Min);
			Site.RoadDistance = BorderDistance(Result.RoadDistance, Site.Min);

			Site.FertilityScore = FMath::Clamp(Site.Fertility / 100.f, 0.f, 1.f);
			Site.WaterScore = DistanceScore(Site.WaterDistance, InSettings.WaterNear, InSettings.WaterFar);
			Site.RoadScore = DistanceScore(Site.RoadDistance, InSettings.RoadNear, InSettings.RoadFar);
			Site.RoomScore = FMath::Clamp(Site.AreaTiles / RoomTiles, 0.f, 1.f);

			const auto Score = WeightSum <= 0.f ? 0.f
				: (InSettings.FertilityWeight * Site.FertilityScore + InSettings.WaterWeight * Site.WaterScore
					+ InSettings.RoadWeight * Site.RoadScore + InSettings.RoomWeight * Site.RoomScore) / WeightSum;
			Site.Score = FMath::Clamp(FMath::RoundToInt32(Score * 100.f), 0, 100);

			Candidates.Add({ Score, Candidates.Num(), Site });
		}
	}

	Candidates.Sort([](const FCandidate& A, const FCandidate& B)
	{
		return A.Score != B.Score ? A.Score > B.Score : A.Order < B.Order;
	});

	// Best first, skipping plots too close to one already taken. Two plots of the same size are too
	// close when their corners are less than a plot plus the spacing apart on both axes, so only
	// sites in the neighbouring cells of a grid that coarse need to be compared.
	const int32 Reach = PlotSize + FMath::Max(0, InSettings.MinSpacing);
	TMap<FIntPoint, TArray<int32>> Cells;
	for (const auto& Candidate : Candidates)
	{
		const auto Min = Candidate.Site.Min;
		const auto Cell = FIntPoint(Min.X / Reach, Min.Y / Reach);

		auto bTooClose = false;
		for (int32 DY = -1; DY <= 1 && !bTooClose; ++DY)
		{
			for (int32 DX = -1; DX <= 1 && !bTooClose; ++DX)
			{
				const auto* Taken = Cells.Find(Cell + FIntPoint(DX, DY));
				if (!Taken) continue;
				for (const int32 SiteIndex : *Taken)
				{
					const auto Other = Result.Sites[SiteIndex].Min;
					if (FMath::Abs(Other.X - Min.X) >= Reach || FMath::Abs(Other.Y - Min.Y) >= Reach) continue;

					bTooClose = true;
					break;
				}
			}
		}
		if (bTooClose) continue;

		Cells.FindOrAdd(Cell).Add(Result.Sites.Num());
		Result.Sites.Add(Candidate.Site);
	}
	return Result;
}
