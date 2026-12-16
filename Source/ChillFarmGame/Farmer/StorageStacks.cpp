#include "StorageStacks.h"

namespace StorageStacks
{
	FStackAdd Add(int32 InCurrent, int32 InAmount)
	{
		if (InAmount <= 0) return FStackAdd{ InCurrent, 0 };

		// A stack already over the limit does not grow: the whole amount goes to leftover.
		if (InCurrent >= MaxStack) return FStackAdd{ InCurrent, InAmount };

		const auto Room = MaxStack - InCurrent;
		if (InAmount <= Room) return FStackAdd{ InCurrent + InAmount, 0 };
		return FStackAdd{ MaxStack, InAmount - Room };
	}

	int32 GetSlotsNeeded(int32 InCount)
	{
		if (InCount <= 0) return 0;
		return FMath::DivideAndRoundUp(InCount, MaxStack);
	}
}
