#include "RomanText.h"

namespace RomanText
{
	// One table, biggest first: value and symbol in order. A greedy pass reads it top
	// down, so 4 becomes IV and 9 becomes IX without special cases.
	namespace
	{
		struct FRomanPair
		{
			int32 Value;
			const TCHAR* Symbol;
		};

		// Written once; the only place any numeral is decided.
		const FRomanPair Table[] =
		{
			{ 1000, TEXT("M") },
			{ 900,  TEXT("CM") },
			{ 500,  TEXT("D") },
			{ 400,  TEXT("CD") },
			{ 100,  TEXT("C") },
			{ 90,   TEXT("XC") },
			{ 50,   TEXT("L") },
			{ 40,   TEXT("XL") },
			{ 10,   TEXT("X") },
			{ 9,    TEXT("IX") },
			{ 5,    TEXT("V") },
			{ 4,    TEXT("IV") },
			{ 1,    TEXT("I") },
		};
	}

	FString Format(int32 InNumber)
	{
		if (InNumber < 1 || InNumber > 3999)
		{
			return FString();
		}

		FString Result;
		int32 Remaining = InNumber;
		for (const FRomanPair& Pair : Table)
		{
			while (Remaining >= Pair.Value)
			{
				Remaining -= Pair.Value;
				Result += Pair.Symbol;
			}
		}
		return Result;
	}
}
