#include "OrdinalText.h"

namespace OrdinalText
{
	FString Format(int32 InNumber)
	{
		// 11, 12 and 13 take th however the number before them looks; the rest follow the last digit.
		const int32 LastTwo = FMath::Abs(InNumber) % 100;
		if (LastTwo >= 11 && LastTwo <= 13) return FString::Printf(TEXT("%dth"), InNumber);

		switch (LastTwo % 10)
		{
		case 1: return FString::Printf(TEXT("%dst"), InNumber);
		case 2: return FString::Printf(TEXT("%dnd"), InNumber);
		case 3: return FString::Printf(TEXT("%drd"), InNumber);
		default: return FString::Printf(TEXT("%dth"), InNumber);
		}
	}
}
