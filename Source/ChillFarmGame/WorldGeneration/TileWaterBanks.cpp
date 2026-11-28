#include "TileWaterBanks.h"

#include "TileGrid.h"
#include "TileGridLayout.h"


bool FTileWaterBankField::IsBankCorner(const FTileGrid& InGrid, const FIntPoint& InCorner)
{
	for (int32 DY = -1; DY <= 0; ++DY)
	{
		for (int32 DX = -1; DX <= 0; ++DX)
		{
			const FIntPoint Tile(InCorner.X + DX, InCorner.Y + DY);
			if (InGrid.Contains(Tile) && !InGrid.GetTile(Tile).IsWater()) return true;
		}
	}
	return false;
}

FTileWaterBankField FTileWaterBankField::Compute(const FTileGrid& InGrid, const FIntPoint& InFirst, const FIntPoint& InEnd, float InMaxDistance)
{
	FTileWaterBankField Field;
	Field.MaxDistance = FMath::Max(0.f, InMaxDistance);

	// Any bank within MaxDistance of the area's corners lies within this many corners of it, and so
	// does every path to it that is no longer than MaxDistance: the window gives exact capped distances.
	const int32 Margin = FMath::CeilToInt32(Field.MaxDistance) + 1;
	const FIntPoint MapCorners = InGrid.GetSize();
	Field.WindowMin = FIntPoint(FMath::Clamp(InFirst.X - Margin, 0, MapCorners.X), FMath::Clamp(InFirst.Y - Margin, 0, MapCorners.Y));
	Field.WindowMax = FIntPoint(FMath::Clamp(InEnd.X + Margin, 0, MapCorners.X), FMath::Clamp(InEnd.Y + Margin, 0, MapCorners.Y));

	const int32 Width = Field.WindowMax.X - Field.WindowMin.X + 1;
	const int32 Height = Field.WindowMax.Y - Field.WindowMin.Y + 1;
	if (Width <= 0 || Height <= 0) return Field;

	TArray<float>& D = Field.Distances;
	D.SetNumUninitialized(Width * Height);
	for (int32 Y = 0; Y < Height; ++Y)
	{
		for (int32 X = 0; X < Width; ++X)
		{
			const bool bBank = IsBankCorner(InGrid, Field.WindowMin + FIntPoint(X, Y));
			D[Y * Width + X] = bBank ? 0.f : Field.MaxDistance;
		}
	}

	// Two-pass chamfer distance: each pass takes the four neighbours already visited in its direction.
	constexpr float Diagonal = UE_SQRT_2;
	auto Relax = [&D, Width, Height](int32 X, int32 Y, int32 DX, int32 DY, float Step)
	{
		const int32 NX = X + DX;
		const int32 NY = Y + DY;
		if (NX < 0 || NY < 0 || NX >= Width || NY >= Height) return;
		float& Here = D[Y * Width + X];
		Here = FMath::Min(Here, D[NY * Width + NX] + Step);
	};

	for (int32 Y = 0; Y < Height; ++Y)
	{
		for (int32 X = 0; X < Width; ++X)
		{
			Relax(X, Y, -1, 0, 1.f);
			Relax(X, Y, 0, -1, 1.f);
			Relax(X, Y, -1, -1, Diagonal);
			Relax(X, Y, 1, -1, Diagonal);
		}
	}
	for (int32 Y = Height - 1; Y >= 0; --Y)
	{
		for (int32 X = Width - 1; X >= 0; --X)
		{
			Relax(X, Y, 1, 0, 1.f);
			Relax(X, Y, 0, 1, 1.f);
			Relax(X, Y, 1, 1, Diagonal);
			Relax(X, Y, -1, 1, Diagonal);
		}
	}
	return Field;
}

float FTileWaterBankField::GetCornerDistance(const FIntPoint& InCorner) const
{
	if (InCorner.X < WindowMin.X || InCorner.Y < WindowMin.Y || InCorner.X > WindowMax.X || InCorner.Y > WindowMax.Y) return MaxDistance;

	const int32 Width = WindowMax.X - WindowMin.X + 1;
	return Distances[(InCorner.Y - WindowMin.Y) * Width + (InCorner.X - WindowMin.X)];
}

uint8 FTileWaterBankField::GetLandNeighborMask(const FTileGrid& InGrid, const FIntPoint& InTile)
{
	uint8 Mask = 0;
	int32 Bit = 0;
	for (int32 DY = -1; DY <= 1; ++DY)
	{
		for (int32 DX = -1; DX <= 1; ++DX)
		{
			if (DX == 0 && DY == 0) continue;
			const FIntPoint Neighbor(InTile.X + DX, InTile.Y + DY);
			if (InGrid.Contains(Neighbor) && !InGrid.GetTile(Neighbor).IsWater()) Mask |= static_cast<uint8>(1 << Bit);
			++Bit;
		}
	}
	return Mask;
}

void FTileWaterBankField::MakeCustomData(const FTileGrid& InGrid, const FIntPoint& InTile, float (&OutData)[NumCustomDataFloats]) const
{
	const FTileGridLayout& Layout = InGrid.GetLayout();
	OutData[0] = GetCornerDistance(InTile);
	OutData[1] = GetCornerDistance(InTile + FIntPoint(1, 0));
	OutData[2] = GetCornerDistance(InTile + FIntPoint(0, 1));
	OutData[3] = GetCornerDistance(InTile + FIntPoint(1, 1));
	OutData[4] = static_cast<float>(Layout.Origin.X + static_cast<double>(InTile.X) * Layout.TileSize);
	OutData[5] = static_cast<float>(Layout.Origin.Y + static_cast<double>(InTile.Y) * Layout.TileSize);
	OutData[6] = Layout.TileSize;
	OutData[7] = static_cast<float>(GetLandNeighborMask(InGrid, InTile));
}
