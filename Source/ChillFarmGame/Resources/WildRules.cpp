#include "WildRules.h"

#include "BerryRegrowth.h"


namespace WildRules
{
	namespace
	{
		constexpr float SaplingSize = 0.3f;
		constexpr float YoungSize = 0.65f;
	}

	float GetSize(ETreeGrowth InStage)
	{
		switch (InStage)
		{
			case ETreeGrowth::Sapling: return SaplingSize;
			case ETreeGrowth::Young:   return YoungSize;
			case ETreeGrowth::Grown:   return 1.f;
			default:                   return 0.f;
		}
	}

	bool IsSapling(float InGrowth)
	{
		return InGrowth <= SaplingSize + UE_KINDA_SMALL_NUMBER;
	}

	int32 ScaleBySize(int32 InFull, float InGrowth)
	{
		return FMath::Max(1, FMath::RoundToInt32(InFull * FMath::Clamp(InGrowth, 0.f, 1.f)));
	}

	bool BearsBerries(int32 InResourceSeed)
	{
		return MurmurFinalize32(static_cast<uint32>(InResourceSeed)) % BerryBushOneIn == 0;
	}

	int32 GetBerries(TOptional<int32> InPickedDay, int32 InToday, EFarmSeason InSeason)
	{
		if (InSeason == EFarmSeason::Winter) return 0;
		return InPickedDay.IsSet() ? BerryRegrowth::Berries(InToday - InPickedDay.GetValue()) : BerryRegrowth::MaxBerries;
	}
}
