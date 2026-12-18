#include "GemValue.h"

namespace GemValue
{
	int32 Value(int32 InCarats, int32 InClarity)
	{
		const auto Carats = FMath::Max(InCarats, 0);
		const auto Clarity = FMath::Clamp(InClarity, 0, MaxClarity);
		return Carats * PricePerCarat * (Clarity + 1);
	}
}
