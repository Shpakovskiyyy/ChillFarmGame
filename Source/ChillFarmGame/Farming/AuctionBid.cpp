#include "AuctionBid.h"

namespace AuctionBid
{
	int32 NextBid(int32 InCurrent)
	{
		const int32 Step = FMath::Max(10, InCurrent / 20);
		return FMath::Max(0, InCurrent) + Step;
	}
}
