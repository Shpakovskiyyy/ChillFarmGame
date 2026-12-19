// Getting wet in rain: rain soaks the farmer, dry weather dries them off.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Wetness.h"

using namespace TileTestUtils;

namespace WetnessSpecPrivate
{
	constexpr float WetnessTolerance = 0.001f;
}

BEGIN_DEFINE_SPEC(FWetnessSpec, "ChillFarmGame.Farmer.Wetness", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FWetnessSpec)

void FWetnessSpec::Define()
{
	Describe("After", [this]()
	{
		It("wets in the rain", [this]()
		{
			TestTrue(TEXT("10 seconds of rain from dry"), FMath::IsNearlyEqual(Wetness::After(0.f, 10.f, true), 0.2f, WetnessSpecPrivate::WetnessTolerance));
		});

		It("dries in the calm", [this]()
		{
			TestTrue(TEXT("10 calm seconds from half"), FMath::IsNearlyEqual(Wetness::After(0.5f, 10.f, false), 0.4f, WetnessSpecPrivate::WetnessTolerance));
		});

		It("stays clamped at 1 when soaked", [this]()
		{
			TestTrue(TEXT("rain past full"), FMath::IsNearlyEqual(Wetness::After(0.9f, 30.f, true), 1.f, WetnessSpecPrivate::WetnessTolerance));
		});

		It("stays clamped at 0 when dry", [this]()
		{
			TestTrue(TEXT("calm past empty"), FMath::IsNearlyEqual(Wetness::After(0.1f, 60.f, false), 0.f, WetnessSpecPrivate::WetnessTolerance));
		});

		It("ignores negative seconds", [this]()
		{
			TestTrue(TEXT("negative seconds change nothing"), FMath::IsNearlyEqual(Wetness::After(0.3f, -5.f, true), 0.3f, WetnessSpecPrivate::WetnessTolerance));
		});
	});
}

#endif
