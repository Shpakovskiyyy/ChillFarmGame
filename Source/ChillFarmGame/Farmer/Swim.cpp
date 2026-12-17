#include "Swim.h"

namespace Swim
{
	float SpeedFor(int32 InDepth)
	{
		if (InDepth <= 0) return SurfaceSpeed;
		if (InDepth == 1) return WadingSpeed;
		return DeepSpeed;
	}
}
