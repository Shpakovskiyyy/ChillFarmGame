#include "WeightText.h"

namespace WeightText
{
	FString Format(int32 InGrams)
	{
		if (InGrams <= 0) return TEXT("0 g");
		if (InGrams < 1000) return FString::Printf(TEXT("%d g"), InGrams);
		return FString::Printf(TEXT("%d.%d kg"), InGrams / 1000, (InGrams % 1000) / 100);
	}
}
