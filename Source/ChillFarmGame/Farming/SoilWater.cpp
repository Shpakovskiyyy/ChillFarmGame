#include "SoilWater.h"

namespace SoilWater
{
	// The scale the drying formula measures moisture against: a fully moist ground is only half
	// as dry as bone-dry ground, so it halves the overnight loss at most.
	constexpr int32 MoistureScale = 200;
}

namespace
{
	// Base water lost per night for each soil type, before the moisture slows it.
	int32 GetBaseEvaporation(ETileType InSoil)
	{
		switch (InSoil)
		{
		case ETileType::Sand: return 30;
		case ETileType::Dirt: return 15;
		case ETileType::Farmland: return 15;
		case ETileType::Grass: return 12;
		default: return 0; // rock, water and road: not simulated
		}
	}

	int32 ClampLevel(int32 InLevel)
	{
		return FMath::Clamp(InLevel, 0, SoilWater::MaxLevel);
	}

	int32 ClampMoisture(int32 InMoisturePercent)
	{
		return FMath::Clamp(InMoisturePercent, 0, 100);
	}
}

int32 SoilWater::Add(int32 InLevel, int32 InAmount)
{
	return ClampLevel(InLevel + InAmount);
}

int32 SoilWater::GetEvaporation(ETileType InSoil, int32 InMoisturePercent)
{
	// Moist ground slows the drying: the loss is scaled down by how moist it is, rounded down.
	const int32 Base = GetBaseEvaporation(InSoil);
	if (Base == 0)
	{
		return 0;
	}
	const int32 Moisture = ClampMoisture(InMoisturePercent);
	return Base * (MoistureScale - Moisture) / MoistureScale;
}

int32 SoilWater::Evaporate(int32 InLevel, ETileType InSoil, int32 InMoisturePercent)
{
	return ClampLevel(InLevel - GetEvaporation(InSoil, InMoisturePercent));
}

float SoilWater::GetWaterFactor(int32 InLevel, const FSoilWaterRange& InRange)
{
	const int32 Level = ClampLevel(InLevel);

	if (Level < InRange.Min)
	{
		if (InRange.Min <= 0)
		{
			return 1.f;
		}
		return static_cast<float>(Level) / static_cast<float>(InRange.Min);
	}

	// No upper side once the range reaches the top: every level above Min is fine.
	if (InRange.Max >= MaxLevel)
	{
		return 1.f;
	}

	if (Level <= InRange.Max)
	{
		return 1.f;
	}

	// Above the range it falls in a straight line to 0 at the top level.
	const float Over = static_cast<float>(Level - InRange.Max);
	const float Span = static_cast<float>(MaxLevel - InRange.Max);
	return FMath::Clamp(1.f - Over / Span, 0.f, 1.f);
}
