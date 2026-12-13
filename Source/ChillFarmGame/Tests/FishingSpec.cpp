// The bite chance a cast faces.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Fishing.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FFishingSpec, "ChillFarmGame.Farming.Fishing", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FFishingSpec)

void FFishingSpec::Define()
{
	Describe("GetBiteChancePercent", [this]()
	{
		It("starts at the base chance", [this]()
		{
			TestEq(*this, TEXT("Spring noon, dry"), Fishing::GetBiteChancePercent(EFarmSeason::Spring, 12.f, false), 30);
		});

		It("adds the bonus in the bite hours", [this]()
		{
			TestEq(*this, TEXT("Spring morning"), Fishing::GetBiteChancePercent(EFarmSeason::Spring, 7.f, false), 45);
			TestEq(*this, TEXT("Hour 9 is outside"), Fishing::GetBiteChancePercent(EFarmSeason::Spring, 9.f, false), 30);
			TestEq(*this, TEXT("Hour 21 is outside"), Fishing::GetBiteChancePercent(EFarmSeason::Spring, 21.f, false), 30);
		});

		It("adds rain and the evening bonus", [this]()
		{
			TestEq(*this, TEXT("Summer evening, rain"), Fishing::GetBiteChancePercent(EFarmSeason::Summer, 19.f, true), 65);
		});

		It("takes a share away in winter", [this]()
		{
			TestEq(*this, TEXT("Winter noon, dry"), Fishing::GetBiteChancePercent(EFarmSeason::Winter, 12.f, false), 20);
			TestEq(*this, TEXT("Winter morning, rain"), Fishing::GetBiteChancePercent(EFarmSeason::Winter, 6.f, true), 55);
		});
	});
}

#endif
