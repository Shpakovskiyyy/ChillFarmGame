#include "DayPhase.h"

namespace DayPhase
{
	FString Name(float InClockHour)
	{
		// Bring any hour, positive or negative, into 0..24 before naming the phase.
		float Wrapped = FMath::Fmod(InClockHour, 24.f);
		if (Wrapped < 0.f) Wrapped += 24.f;

		if (Wrapped >= MorningStartHour && Wrapped < AfternoonStartHour) return TEXT("Morning");
		if (Wrapped >= AfternoonStartHour && Wrapped < EveningStartHour) return TEXT("Afternoon");
		if (Wrapped >= EveningStartHour && Wrapped < NightStartHour) return TEXT("Evening");
		return TEXT("Night");
	}
}
