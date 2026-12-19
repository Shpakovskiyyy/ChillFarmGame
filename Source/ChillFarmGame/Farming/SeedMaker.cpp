#include "SeedMaker.h"

namespace SeedMaker
{
	namespace SeedMakerRules
	{
		// Quality is clamped to this range.
		constexpr int32 QualityMin = 0;
		constexpr int32 QualityMax = 3;
	}

	int32 Seeds(int32 InQuality)
	{
		const int32 Quality = FMath::Clamp(InQuality, SeedMakerRules::QualityMin, SeedMakerRules::QualityMax);
		return 1 + Quality;
	}

	int32 Total(int32 InQuality, int32 InCrops)
	{
		const int32 Crops = FMath::Max(InCrops, 0);
		return Seeds(InQuality) * Crops;
	}
}
