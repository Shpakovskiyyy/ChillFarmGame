#include "DeliveryFee.h"

namespace DeliveryFee
{
	int32 Fee(int32 InDistanceTiles, int32 InOrderValue)
	{
		if (InOrderValue >= FreeShipValue) return 0;

		const auto Distance = FMath::Max(InDistanceTiles, 0);
		return BaseFee + PerHundredTiles * ((Distance + HundredTiles - 1) / HundredTiles);
	}
}
