#include "ToolCharge.h"

namespace ToolCharge
{
	int32 Level(float InHeldSeconds)
	{
		if (InHeldSeconds >= 2.f) return 3;
		if (InHeldSeconds >= 1.2f) return 2;
		if (InHeldSeconds >= 0.5f) return 1;
		return 0;
	}
}
