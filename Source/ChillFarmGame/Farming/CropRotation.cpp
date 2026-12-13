#include "CropRotation.h"

namespace CropRotation
{
	void Plant(FRotationMemory& InOutMemory, FName InCrop)
	{
		if (InCrop.IsNone()) return;

		if (InCrop == InOutMemory.LastCrop)
		{
			InOutMemory.Repeats = FMath::Min(InOutMemory.Repeats + 1, MaxRepeats);
		}
		else
		{
			InOutMemory.LastCrop = InCrop;
			InOutMemory.Repeats = 0;
		}
	}

	float GetGrowthMultiplier(const FRotationMemory& InMemory)
	{
		return 1.f - static_cast<float>(InMemory.Repeats) * PenaltyPerRepeat;
	}
}
