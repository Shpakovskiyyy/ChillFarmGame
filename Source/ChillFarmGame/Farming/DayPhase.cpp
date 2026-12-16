#include "DayPhase.h"

namespace DayPhase
{
	FString Name(float InClockHour)
	{
		// Bring any hour, positive or negative, into 0..24 before naming the phase.
		float Wrapped = FMath::Fmod(InClockHour, 24.f);
		if (Wrapped < 0.f) Wrapped += 24.f;

		if (Wrapped >= 5.f && Wrapped < 12.f) return TEXT("Morning");
		if (Wrapped >= 12.f && Wrapped < 17.f) return TEXT("Afternoon");
		if (Wrapped >= 17.f && Wrapped < 21.f) return TEXT("Evening");
		return TEXT("Night");
	}
}
