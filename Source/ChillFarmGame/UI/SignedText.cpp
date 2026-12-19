#include "SignedText.h"

namespace SignedText
{
	FString Format(int32 InChange)
	{
		if (InChange > 0) return FString::Printf(TEXT("+%d"), InChange);
		return FString::Printf(TEXT("%d"), InChange);
	}
}
