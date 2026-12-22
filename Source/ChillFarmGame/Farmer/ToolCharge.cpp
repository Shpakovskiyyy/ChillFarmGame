#include "ToolCharge.h"

namespace ToolCharge
{
	// The hold time that reaches the top charge level.
	inline constexpr float TopHoldSeconds = 2.f;

	// The hold time that reaches the second charge level.
	inline constexpr float HighHoldSeconds = 1.2f;

	// The hold time that reaches the first charge level.
	inline constexpr float LowHoldSeconds = 0.5f;

	// The level at the top of the charge.
	inline constexpr int32 TopLevel = 3;

	// The level reached from the high hold time.
	inline constexpr int32 HighLevel = 2;

	// The level reached from the low hold time.
	inline constexpr int32 LowLevel = 1;

	int32 Level(float InHeldSeconds)
	{
		if (InHeldSeconds >= TopHoldSeconds) return TopLevel;
		if (InHeldSeconds >= HighHoldSeconds) return HighLevel;
		if (InHeldSeconds >= LowHoldSeconds) return LowLevel;
		return 0;
	}
}
