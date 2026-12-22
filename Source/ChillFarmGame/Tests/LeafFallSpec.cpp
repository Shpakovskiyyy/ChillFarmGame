// How many falling leaves drift through the air on an autumn day.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "LeafFall.h"

using namespace TileTestUtils;

namespace LeafFallSpecPrivate
{
	constexpr float LeafFallTolerance = 0.001f;

	bool NearAmount(float InActual, float InExpected)
	{
		return FMath::IsNearlyEqual(InActual, InExpected, LeafFallTolerance);
	}
}

BEGIN_DEFINE_SPEC(FLeafFallSpec, "ChillFarmGame.Sky.LeafFall", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FLeafFallSpec)

void FLeafFallSpec::Define()
{
	using namespace LeafFallSpecPrivate;

	Describe("Amount", [this]()
	{
		It("is 0 outside the autumn days", [this]()
		{
			TestTrue(TEXT("Day 0"), NearAmount(LeafFall::Amount(0), 0.f));
			TestTrue(TEXT("Day 29"), NearAmount(LeafFall::Amount(29), 0.f));
			TestTrue(TEXT("Day 100"), NearAmount(LeafFall::Amount(100), 0.f));
			TestTrue(TEXT("Negative day"), NearAmount(LeafFall::Amount(-5), 0.f));
		});

		It("is flat and low in the first week", [this]()
		{
			for (const int32 Day : { 1, 2, 4, 7 })
			{
				TestTrue(FString::Printf(TEXT("Day %d"), Day), NearAmount(LeafFall::Amount(Day), 0.2f));
			}
		});

		It("rises in a straight line to the full amount by day 21", [this]()
		{
			TestTrue(TEXT("Day 14"), NearAmount(LeafFall::Amount(14), 0.6f));
			// Halfway between the two flat stretches, day 14, is the middle of the line.
			TestTrue(TEXT("Day 8"), NearAmount(LeafFall::Amount(8), 0.2f + 0.8f / 14.f));
			TestTrue(TEXT("Day 20"), NearAmount(LeafFall::Amount(20), 0.2f + 13.f * 0.8f / 14.f));
		});

		It("is full from day 21 to the end of the season", [this]()
		{
			for (const int32 Day : { 21, 24, 28 })
			{
				TestTrue(FString::Printf(TEXT("Day %d"), Day), NearAmount(LeafFall::Amount(Day), 1.f));
			}
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
