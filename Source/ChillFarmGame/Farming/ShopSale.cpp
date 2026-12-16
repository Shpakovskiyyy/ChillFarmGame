#include "ShopSale.h"

namespace ShopSale
{
	int32 DiscountPercent(int32 InDay)
	{
		if (InDay < 1) return 0;
		return (InDay % SaleEveryDays) == 0 ? SalePercent : 0;
	}

	int32 Apply(int32 InPrice, int32 InDay)
	{
		if (InPrice <= 0) return 0;
		const int32 Discount = DiscountPercent(InDay);
		// Round down, then never below 1 for a price of 1 or more.
		const int32 Reduced = InPrice * (100 - Discount) / 100;
		return FMath::Max(Reduced, 1);
	}
}
