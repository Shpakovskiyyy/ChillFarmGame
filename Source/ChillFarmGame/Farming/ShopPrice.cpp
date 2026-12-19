#include "ShopPrice.h"
#include "ShopDiscount.h"
#include "ShopSale.h"

namespace ShopPrice
{
	int32 Get(int32 InBasePrice, int32 InDay, int32 InHearts)
	{
		return ShopDiscount::Price(ShopSale::Apply(InBasePrice, InDay), InHearts);
	}
}
