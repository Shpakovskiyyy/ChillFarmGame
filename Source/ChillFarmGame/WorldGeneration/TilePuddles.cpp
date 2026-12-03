#include "TilePuddles.h"

#include "TileGrid.h"


namespace TilePuddlesPrivate
{
	// 0..1, the same for a tile every time, different between neighbours.
	float Hash01(const FIntPoint& InTile)
	{
		uint32 Hash = HashCombine(GetTypeHash(InTile.X) * 0x9E3779B1u, GetTypeHash(InTile.Y) * 0x85EBCA77u);
		Hash ^= Hash >> 15;
		Hash *= 0x2C1B3C6Du;
		Hash ^= Hash >> 12;
		return static_cast<float>(Hash & 0xFFFFFFu) / static_cast<float>(0xFFFFFFu);
	}

	// True when the neighbour's water runs down onto a tile at InHeight: it stands higher, or it is a
	// slope rising from the same level.
	bool DrainsInto(const FTileData& InNeighbour, uint8 InHeight)
	{
		if (!InNeighbour.IsGenerated() || InNeighbour.IsWater()) return false;
		return InNeighbour.Height > InHeight || (InNeighbour.Height == InHeight && InNeighbour.IsSlope());
	}
}

float TilePuddles::GetTypeCapacity(ETileType InType)
{
	switch (InType)
	{
	case ETileType::Road: return 0.65f;
	case ETileType::Dirt: return 0.55f;
	case ETileType::Farmland: return 0.5f;
	default: return 0.f;
	}
}

bool TilePuddles::CanHoldWater(const FTileData& InTile)
{
	return InTile.IsGenerated() && !InTile.IsSlope() && GetTypeCapacity(InTile.Type) > 0.f;
}

float TilePuddles::GetCapacity(const FTileGrid& InGrid, const FIntPoint& InTile)
{
	using namespace TilePuddlesPrivate;

	const FTileGridLayout& Layout = InGrid.GetLayout();
	if (!Layout.Contains(InTile)) return 0.f;
	const FTileData& Tile = InGrid.GetTile(InTile);
	if (!CanHoldWater(Tile)) return 0.f;

	int32 Higher = 0;
	for (int32 DY = -1; DY <= 1; ++DY)
	{
		for (int32 DX = -1; DX <= 1; ++DX)
		{
			const FIntPoint Neighbour(InTile.X + DX, InTile.Y + DY);
			if ((DX != 0 || DY != 0) && Layout.Contains(Neighbour) && DrainsInto(InGrid.GetTile(Neighbour), Tile.Height)) ++Higher;
		}
	}

	const float Own = 1.f + TileVariation * (2.f * Hash01(InTile) - 1.f);
	return FMath::Clamp((GetTypeCapacity(Tile.Type) + LowSpotPerHigherNeighbour * Higher) * Own, 0.f, 1.f);
}

uint8 TilePuddles::GetDryEdges(const FTileGrid& InGrid, const FIntPoint& InTile)
{
	const FTileGridLayout& Layout = InGrid.GetLayout();
	if (!Layout.Contains(InTile)) return NorthEdge | EastEdge | SouthEdge | WestEdge;
	const uint8 Height = InGrid.GetTile(InTile).Height;

	const TPair<FIntPoint, uint8> Sides[] = {
		{ FIntPoint(0, -1), NorthEdge },
		{ FIntPoint(1, 0), EastEdge },
		{ FIntPoint(0, 1), SouthEdge },
		{ FIntPoint(-1, 0), WestEdge },
	};
	uint8 Dry = 0;
	for (const TPair<FIntPoint, uint8>& Side : Sides)
	{
		const FIntPoint Neighbour = InTile + Side.Key;
		const bool bWet = Layout.Contains(Neighbour) && CanHoldWater(InGrid.GetTile(Neighbour)) && InGrid.GetTile(Neighbour).Height == Height;
		if (!bWet) Dry |= Side.Value;
	}
	return Dry;
}

void TilePuddles::MakeCustomData(const FTileGrid& InGrid, const FIntPoint& InTile, float OutData[NumCustomDataFloats])
{
	OutData[0] = GetCapacity(InGrid, InTile);
	OutData[1] = static_cast<float>(GetDryEdges(InGrid, InTile));
}
