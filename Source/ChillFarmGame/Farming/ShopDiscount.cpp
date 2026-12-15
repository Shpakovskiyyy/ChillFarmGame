#include "ShopDiscount.h"

namespace ShopDiscount
{
	int32 Price(int32 InBasePrice, int32 InHearts)
	{
		if (InBasePrice <= 0) return 0;

		const int32 Hearts = FMath::Clamp(InHearts, 0, MaxHearts);
		const int32 Percent = 100 - Hearts * DiscountPercentPerHeart;
		// int64 so a large base price cannot overflow, and the division floors on a positive value.
		const int64 Discounted = static_cast<int64>(InBasePrice) * Percent / 100;
		return static_cast<int32>(FMath::Max<int64>(Discounted, 1));
	}
}
