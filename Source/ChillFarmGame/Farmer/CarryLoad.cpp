#include "CarryLoad.h"

namespace CarryLoad
{
	float SpeedFor(float InLoad, float InCapacity)
	{
		if (InCapacity <= 0.f) return FullSpeed;

		const auto Load = FMath::Max(InLoad, 0.f);
		if (Load > InCapacity) return OverCapacitySpeed;

		// From half the capacity to all of it, fall in a straight line to AtCapacitySpeed.
		const auto HalfCapacity = InCapacity * 0.5f;
		if (Load <= HalfCapacity) return FullSpeed;

		const auto Progress = (Load - HalfCapacity) / (InCapacity - HalfCapacity);
		return FullSpeed + Progress * (AtCapacitySpeed - FullSpeed);
	}
}
