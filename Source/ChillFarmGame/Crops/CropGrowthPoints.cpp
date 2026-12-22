#include "CropGrowthPoints.h"

namespace CropGrowthPoints
{
	// The health a crop loses per stress point on a dry night.
	inline constexpr int32 HealthLostPerStress = 5;

	// The health a crop recovers on a comfortable night.
	inline constexpr int32 HealthRecovered = 10;

	// Fertility is given as a percent, so it runs up to a whole percent.
	inline constexpr int32 PercentOf = 100;

	float GetNightlyGrowth(float InBaseRate, float InWaterFactor, int32 InFertilityPercent, float InSunlight01)
	{
		const auto Base = FMath::Max(0.f, InBaseRate);
		const auto Water = FMath::Clamp(InWaterFactor, 0.f, 1.f);
		const auto Sunlight = FMath::Clamp(InSunlight01, 0.f, 1.f);
		const auto Fertility = static_cast<float>(FMath::Clamp(InFertilityPercent, 0, PercentOf));

		// Poor soil slows a crop but does not stop it: the fertility factor is 0.5 at no fertility, 1.0 at 100.
		const auto FertilityFactor = 0.5f + Fertility / 200.f;
		return Base * Water * FertilityFactor * Sunlight;
	}

	int32 GetStage(float InTotalGrowth, TConstArrayView<float> InThresholds)
	{
		int32 Stage = 0;
		for (const auto Threshold : InThresholds)
			if (InTotalGrowth >= Threshold) ++Stage;
		return Stage;
	}

	void ApplyNight(FCropHealth& InOutHealth, float InWaterFactor)
	{
		if (IsWithered(InOutHealth)) return;

		if (InWaterFactor < ComfortableWaterFactor)
		{
			InOutHealth.Stress = FMath::Min(MaxStress, InOutHealth.Stress + 1);
			InOutHealth.Health = FMath::Max(0, InOutHealth.Health - HealthLostPerStress * InOutHealth.Stress);
		}
		else
		{
			InOutHealth.Stress = FMath::Max(0, InOutHealth.Stress - 1);
			InOutHealth.Health = FMath::Min(FullHealth, InOutHealth.Health + HealthRecovered);
		}
	}

	bool IsWithered(const FCropHealth& InHealth)
	{
		return InHealth.Health <= 0;
	}

	int32 GetHarvestYield(int32 InBaseYield, int32 InHealth)
	{
		if (InBaseYield <= 0) return 0;

		const auto Health = FMath::Clamp(InHealth, 0, FullHealth);
		if (Health <= 0) return 0;

		// Halves up, in integer arithmetic: (exact * 2 + 100) / 200 would drift, so round the
		// product over 100 with (product + 50) / 100.
		return FMath::Max(1, (InBaseYield * Health + 50) / 100);
	}
}
