#include "Climb.h"

namespace Climb
{
	int32 Cost(int32 InLevelChange)
	{
		if (InLevelChange >= 0) return InLevelChange * CostPerLevelUp;
		return -InLevelChange * CostPerLevelDown;
	}
}
