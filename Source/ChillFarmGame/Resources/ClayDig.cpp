#include "ClayDig.h"

namespace ClayDig
{
	int32 Clay(int32 InShovelLevel, bool bNearWater)
	{
		const int32 Level = FMath::Clamp(InShovelLevel, 0, MaxShovelLevel);
		int32 Count = 1 + Level;
		if (bNearWater) Count *= 2;
		return Count;
	}
}
