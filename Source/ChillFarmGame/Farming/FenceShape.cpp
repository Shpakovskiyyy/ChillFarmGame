#include "FenceShape.h"

uint8 FenceShape::GetMask(const FIntPoint& InTile, const TSet<FIntPoint>& InFences)
{
	uint8 Mask = 0;
	if (InFences.Contains(FIntPoint(InTile.X, InTile.Y - 1))) Mask |= MaskBitNorth;
	if (InFences.Contains(FIntPoint(InTile.X + 1, InTile.Y))) Mask |= MaskBitEast;
	if (InFences.Contains(FIntPoint(InTile.X, InTile.Y + 1))) Mask |= MaskBitSouth;
	if (InFences.Contains(FIntPoint(InTile.X - 1, InTile.Y))) Mask |= MaskBitWest;
	return Mask;
}

EFenceShape FenceShape::GetShape(uint8 InMask)
{
	const uint8 Mask = InMask & 0x0F;
	switch (FMath::CountBits(Mask))
	{
	case 0:
		return EFenceShape::Post;
	case 1:
		return EFenceShape::End;
	case 2:
		// 1|4 and 2|8 are opposite pairs, the rest are corners.
		return (Mask == (MaskBitNorth | MaskBitSouth) || Mask == (MaskBitEast | MaskBitWest))
			? EFenceShape::Straight
			: EFenceShape::Corner;
	case 3:
		return EFenceShape::Tee;
	default:
		return EFenceShape::Cross;
	}
}

int32 FenceShape::GetYaw(uint8 InMask)
{
	// Indexed by mask. Turning a quarter clockwise moves north to east, so each bit one up.
	static constexpr int32 YawByMask[] = { 0, 0, 90, 0, 180, 0, 90, 0, 270, 270, 90, 270, 180, 180, 90, 0 };
	return YawByMask[InMask & 0x0F];
}
