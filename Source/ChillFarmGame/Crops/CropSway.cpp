#include "CropSway.h"

namespace CropSway
{
	float GetAmplitude(float InWindSpeed, float InGrowth01)
	{
		const float Strength = FMath::GetMappedRangeValueClamped(
			FVector2d(CalmSpeed, FullSpeed), FVector2d(0.f, 1.f), InWindSpeed);
		const float Growth = FMath::Clamp(InGrowth01, 0.f, 1.f);
		return Strength * MaxSwayCm * Growth;
	}
}
