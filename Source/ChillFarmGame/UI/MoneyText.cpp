#include "MoneyText.h"

namespace MoneyText
{
	FString Format(int32 InAmount)
	{
		// int64 so that the most negative int32 can be negated without overflowing.
		int64 Remaining = InAmount < 0 ? -static_cast<int64>(InAmount) : static_cast<int64>(InAmount);

		// Read right to left, putting a comma after every third digit. The digits are taken by hand
		// because FString::FromInt takes an int32 and would truncate the magnitude.
		FString Grouped;
		int32 Count = 0;
		do
		{
			if (Count > 0 && Count % 3 == 0) Grouped.AppendChar(TEXT(','));
			Grouped.AppendChar(static_cast<TCHAR>(static_cast<int32>('0') + Remaining % 10));
			Remaining /= 10;
			++Count;
		} while (Remaining != 0);
		Grouped.ReverseString();

		return FString::Printf(TEXT("%s%s g"), InAmount < 0 ? TEXT("-") : TEXT(""), *Grouped);
	}
}
