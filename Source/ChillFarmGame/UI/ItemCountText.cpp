#include "ItemCountText.h"

namespace ItemCountText
{
	FString Format(int32 InCount)
	{
		if (InCount <= 1) return FString();
		if (InCount < 1000) return FString::Printf(TEXT("x%d"), InCount);
		if (InCount < 10000) return FString::Printf(TEXT("x%d.%dk"), InCount / 1000, (InCount % 1000) / 100);
		return FString::Printf(TEXT("x%dk"), InCount / 1000);
	}
}
