#include "TileGrid.h"


FTileGrid::FTileGrid(const FTileGridLayout& InLayout)
	: Layout(InLayout)
	, WindowSize(InLayout.Size)
{
	Tiles.SetNum(Layout.NumTiles());
}

FTileGrid FTileGrid::CopyWindow(const FIntPoint& InFirst, const FIntPoint& InEnd) const
{
	const auto First = InFirst.ComponentMax(WindowFirst);
	const auto Size = InEnd.ComponentMin(WindowFirst + WindowSize) - First;

	FTileGrid Copy;
	Copy.Layout = Layout;
	if (Size.X <= 0 || Size.Y <= 0) return Copy;

	Copy.WindowFirst = First;
	Copy.WindowSize = Size;
	Copy.Tiles.Reserve(Size.X * Size.Y);
	for (int32 Y = First.Y; Y < First.Y + Size.Y; ++Y) Copy.Tiles.Append(&Tiles[ToIndex(FIntPoint(First.X, Y))], Size.X);
	return Copy;
}

int32 FTileGrid::ToIndex(const FIntPoint& InTile) const
{
	const auto Local = InTile - WindowFirst;
	checkf(Local.X >= 0 && Local.Y >= 0 && Local.X < WindowSize.X && Local.Y < WindowSize.Y,
		TEXT("Tile (%d, %d) is outside the copied window"), InTile.X, InTile.Y);
	return Local.X + Local.Y * WindowSize.X;
}

const FTileData& FTileGrid::GetTile(const FIntPoint& InTile) const
{
	check(Contains(InTile));
	return Tiles[ToIndex(InTile)];
}

const FTileData* FTileGrid::FindTile(const FIntPoint& InTile) const
{
	return Contains(InTile) ? &Tiles[ToIndex(InTile)] : nullptr;
}

ETileField FTileGrid::ApplyMutation(const FIntPoint& InTile, const FTileMutation& InMutation, FTileData* OutBefore)
{
	if (!Contains(InTile) || InMutation.IsEmpty()) return ETileField::None;

	auto& Tile = Tiles[ToIndex(InTile)];
	if (OutBefore) *OutBefore = Tile;

	return InMutation.ApplyTo(Tile);
}

bool FTileGrid::HasNeighborOfType(const FIntPoint& InTile, ETileType InType) const
{
	for (const FIntPoint& Offset : GetCardinalOffsets())
	{
		const auto* Neighbor = FindTile(InTile + Offset);
		if (Neighbor && Neighbor->Type == InType) return true;
	}
	return false;
}

const FIntPoint (&FTileGrid::GetCardinalOffsets())[4]
{
	static const FIntPoint Offsets[4] = { { 0, -1 }, { 1, 0 }, { 0, 1 }, { -1, 0 } };
	return Offsets;
}
