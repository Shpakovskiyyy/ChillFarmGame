#include "Mill.h"

namespace Mill
{
	FMillResult Grind(int32 InWheat)
	{
		const int32 Wheat = FMath::Max(InWheat, 0);
		FMillResult Result;
		Result.Flour = (Wheat / WheatPerBatch) * FlourPerBatch;
		Result.Leftover = Wheat % WheatPerBatch;
		return Result;
	}
}
