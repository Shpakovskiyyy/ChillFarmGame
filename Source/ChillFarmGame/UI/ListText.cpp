#include "ListText.h"

namespace ListText
{
	FString Join(const TArray<FString>& InItems)
	{
		if (InItems.Num() == 0) return FString();
		if (InItems.Num() == 1) return InItems[0];

		FString Result;
		for (int32 i = 0; i < InItems.Num() - 1; ++i)
		{
			if (i > 0) Result += TEXT(", ");
			Result += InItems[i];
		}
		Result += TEXT(" and ");
		Result += InItems.Last();
		return Result;
	}
}
