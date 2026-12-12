// Which crop tiles a storm night hits.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "StormDamage.h"

using namespace TileTestUtils;

namespace StormDamageSpecPrivate
{
	constexpr int32 AreaSize = 40;

	int32 CountHits(int32 InSeed, int32 InDay, int32 InChance)
	{
		int32 Hits = 0;
		for (int32 Y = 0; Y < AreaSize; ++Y)
		{
			for (int32 X = 0; X < AreaSize; ++X)
			{
				if (StormDamage::IsHit(InSeed, InDay, FIntPoint(X, Y), InChance)) ++Hits;
			}
		}
		return Hits;
	}

	// Whether the two rolls disagree on any tile of the area.
	bool DiffersSomewhere(int32 InSeedA, int32 InDayA, int32 InSeedB, int32 InDayB, bool bInSwapped)
	{
		for (int32 Y = 0; Y < AreaSize; ++Y)
		{
			for (int32 X = 0; X < AreaSize; ++X)
			{
				const FIntPoint Other = bInSwapped ? FIntPoint(Y, X) : FIntPoint(X, Y);
				if (StormDamage::IsHit(InSeedA, InDayA, FIntPoint(X, Y), 30) != StormDamage::IsHit(InSeedB, InDayB, Other, 30)) return true;
			}
		}
		return false;
	}
}

using namespace StormDamageSpecPrivate;

BEGIN_DEFINE_SPEC(FStormDamageSpec, "ChillFarmGame.Farming.StormDamage", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FStormDamageSpec)

void FStormDamageSpec::Define()
{
	Describe("Chance", [this]()
	{
		It("is only above 0 for an unprotected crop in a storm", [this]()
		{
			TestEq(*this, TEXT("Storm"), StormDamage::GetChancePercent(EWeatherType::Storm, false), 30);
			TestEq(*this, TEXT("Protected storm"), StormDamage::GetChancePercent(EWeatherType::Storm, true), 0);
			for (const EWeatherType Weather : { EWeatherType::Rain, EWeatherType::Cloudy, EWeatherType::Clear })
			{
				TestEq(*this, TEXT("Calm weather"), StormDamage::GetChancePercent(Weather, false), 0);
				TestEq(*this, TEXT("Calm weather, protected"), StormDamage::GetChancePercent(Weather, true), 0);
			}
		});
	});

	Describe("IsHit", [this]()
	{
		It("never hits at 0 and always hits at 100", [this]()
		{
			TestEq(*this, TEXT("0 percent"), CountHits(7, 12, 0), 0);
			TestEq(*this, TEXT("100 percent"), CountHits(7, 12, 100), AreaSize * AreaSize);
		});

		It("hits about the chance's share of tiles", [this]()
		{
			const int32 Hits = CountHits(7, 12, 30);
			TestTrue(FString::Printf(TEXT("%d hits of 1600 at 30 percent"), Hits), Hits >= 380 && Hits <= 580);
		});

		It("gives the same answer twice", [this]()
		{
			TestFalse(TEXT("Same inputs"), DiffersSomewhere(7, 12, 7, 12, false));
		});

		It("hits other tiles on another day or with another seed", [this]()
		{
			TestTrue(TEXT("Next day"), DiffersSomewhere(7, 12, 7, 13, false));
			TestTrue(TEXT("Other seed"), DiffersSomewhere(7, 12, 8, 12, false));
		});

		It("does not treat (X, Y) and (Y, X) alike", [this]()
		{
			TestTrue(TEXT("Swapped tiles differ"), DiffersSomewhere(7, 12, 7, 12, true));
		});
	});
}

#endif
