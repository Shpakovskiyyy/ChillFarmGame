#include "Haggle.h"

namespace Haggle
{
	int32 Price(int32 InAsking, int32 InCharm)
	{
		const int32 Asking = FMath::Max(InAsking, 0);
		const int32 DiscountPercent = FMath::Clamp(InCharm * CharmPerPercent, 0, MaxDiscountPercent);
		return Asking - Asking * DiscountPercent / 100;
	}
}
