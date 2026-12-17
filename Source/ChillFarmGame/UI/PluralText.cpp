#include "PluralText.h"

namespace PluralText
{
	FString Format(int32 InCount, const FString& InNoun)
	{
		if (InCount == 1)
		{
			return FString::Printf(TEXT("%d %s"), InCount, *InNoun);
		}

		const FString Plural = InNoun.EndsWith(TEXT("s"))
			? InNoun + TEXT("es")
			: InNoun + TEXT("s");
		return FString::Printf(TEXT("%d %s"), InCount, *Plural);
	}
}
