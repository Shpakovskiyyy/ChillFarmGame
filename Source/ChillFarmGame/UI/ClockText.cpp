#include "ClockText.h"

namespace ClockText
{
	FString Format(float InHour)
	{
		const auto Clamped = FMath::Max(InHour, 0.f);
		auto TotalMinutes = FMath::FloorToInt32(Clamped * 60.f);
		TotalMinutes = TotalMinutes - TotalMinutes % 10;   // round down to a step of 10
		TotalMinutes %= 60 * 24;                           // hours wrap modulo 24
		return FString::Printf(TEXT("%d:%02d"), TotalMinutes / 60, TotalMinutes % 60);
	}
}
