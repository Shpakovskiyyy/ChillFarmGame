#include "CropGrowth.h"

#include "CropGrowthPoints.h"
#include "CropType.h"


namespace CropGrowthPrivate
{
	constexpr int32 HundredthsPerNight = 100;

	int32 ToHundredths(float InGrowth)
	{
		return FMath::Max(0, FMath::RoundToInt32(InGrowth * HundredthsPerNight));
	}
}


namespace CropGrowth
{
	bool IsPlantable(const UCropType* InType)
	{
		return InType && InType->NumStages() >= 2 && InType->NumStages() <= MAX_uint8;
	}

	bool IsRipe(const FCropState& InState, const UCropType& InType)
	{
		return InState.Stage >= InType.GetLastStage();
	}

	int32 DaysUntilRipe(const FCropState& InState, const UCropType& InType, float InGrowth)
	{
		if (IsRipe(InState, InType)) return 0;

		int32 Days = -InState.DaysInStage;
		for (int32 Stage = InState.Stage; Stage < InType.GetLastStage(); ++Stage) Days += FMath::Max(1, InType.Stages[Stage].Days);
		const int32 Left = Days * CropGrowthPrivate::HundredthsPerNight - InState.Progress;
		return FMath::Max(1, FMath::DivideAndRoundUp(Left, FMath::Max(1, CropGrowthPrivate::ToHundredths(InGrowth))));
	}

	bool GrowOvernight(FCropState& InOutState, const UCropType& InType, float InGrowth)
	{
		if (IsRipe(InOutState, InType)) return false;

		const int32 Total = InOutState.Progress + CropGrowthPrivate::ToHundredths(InGrowth);
		int32 Days = InOutState.DaysInStage + Total / CropGrowthPrivate::HundredthsPerNight;
		InOutState.Progress = static_cast<uint8>(Total % CropGrowthPrivate::HundredthsPerNight);

		const auto StageBefore = InOutState.Stage;
		while (!IsRipe(InOutState, InType))
		{
			const int32 Needed = FMath::Max(1, InType.Stages[InOutState.Stage].Days);
			if (Days < Needed) break;
			Days -= Needed;
			++InOutState.Stage;
		}
		InOutState.DaysInStage = static_cast<uint8>(FMath::Min<int32>(Days, MAX_uint8));
		if (IsRipe(InOutState, InType))
		{
			// What it grew past ripe is lost.
			InOutState.DaysInStage = 0;
			InOutState.Progress = 0;
			InOutState.NightsRipe = 0;
		}
		return InOutState.Stage != StageBefore;
	}

	void ApplyWater(FCropState& InOutState, float InWaterFactor)
	{
		FCropHealth Health;
		Health.Health = InOutState.Health;
		Health.Stress = InOutState.Stress;
		CropGrowthPoints::ApplyNight(Health, InWaterFactor);
		InOutState.Health = static_cast<uint8>(FMath::Max(MinHealth, Health.Health));
		InOutState.Stress = static_cast<uint8>(Health.Stress);
	}

	void Hurt(FCropState& InOutState, int32 InHealth)
	{
		InOutState.Health = static_cast<uint8>(FMath::Clamp(InOutState.Health - InHealth, MinHealth, CropGrowthPoints::FullHealth));
	}

	ECropRipeness GetRipeness(const FCropState& InState, const UCropType& InType)
	{
		return IsRipe(InState, InType) ? CropRipeness::GetStage(InState.NightsRipe, Windows) : ECropRipeness::Ripe;
	}

	ECropRipeness WaitOvernight(FCropState& InOutState, const UCropType& InType)
	{
		if (IsRipe(InOutState, InType)) InOutState.NightsRipe = static_cast<uint8>(FMath::Min<int32>(InOutState.NightsRipe + 1, MAX_uint8));
		return GetRipeness(InOutState, InType);
	}

	FCropHarvest GetHarvest(const FCropState& InState, const UCropType& InType)
	{
		FCropHarvest Harvest;
		if (!IsRipe(InState, InType)) return Harvest;

		const auto Ripeness = GetRipeness(InState, InType);
		Harvest.bRotten = Ripeness == ECropRipeness::Rotten || Ripeness == ECropRipeness::Fallen;
		if (Harvest.bRotten)
		{
			Harvest.Count = 1;
			return Harvest;
		}

		const int32 Yield = CropGrowthPoints::GetHarvestYield(FMath::Max(1, InType.HarvestYield), InState.Health);
		Harvest.Count = FMath::Max(1, CropRipeness::GetHarvestYield(Ripeness, Yield));
		Harvest.Quality = HarvestQuality::Get(InState.Health, Ripeness == ECropRipeness::Overripe);
		return Harvest;
	}

	bool Regrow(FCropState& InOutState, const UCropType& InType)
	{
		if (InType.RegrowStage == INDEX_NONE || InType.RegrowStage >= InType.GetLastStage()) return false;

		InOutState.Stage = static_cast<uint8>(InType.RegrowStage);
		InOutState.DaysInStage = 0;
		InOutState.Progress = 0;
		InOutState.Fertilizer = 0;
		InOutState.NightsRipe = 0;
		InOutState.bPests = false;
		InOutState.GiantPart = 0;
		return true;
	}
}
