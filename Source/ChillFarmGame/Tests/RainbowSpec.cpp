// A rainbow can be seen the morning after a wet day.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Rainbow.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FRainbowSpec, "ChillFarmGame.Sky.Rainbow", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FRainbowSpec)

void FRainbowSpec::Define()
{
	Describe("IsVisible", [this]()
	{
		It("shows after a rainy night in the morning", [this]()
		{
			TestTrue(TEXT("Rain, Clear, 6"), Rainbow::IsVisible(EWeatherType::Rain, EWeatherType::Clear, 6.f));
			TestTrue(TEXT("Storm, Clear, 10.9"), Rainbow::IsVisible(EWeatherType::Storm, EWeatherType::Clear, 10.9f));
		});

		It("is gone once the morning passes", [this]()
		{
			TestFalse(TEXT("Rain, Clear, 11"), Rainbow::IsVisible(EWeatherType::Rain, EWeatherType::Clear, 11.f));
			TestFalse(TEXT("Rain, Clear, 8, cloudy today"), Rainbow::IsVisible(EWeatherType::Rain, EWeatherType::Cloudy, 8.f));
			TestFalse(TEXT("Clear, Clear, 8"), Rainbow::IsVisible(EWeatherType::Clear, EWeatherType::Clear, 8.f));
			TestFalse(TEXT("Snow, Clear, 8"), Rainbow::IsVisible(EWeatherType::Snow, EWeatherType::Clear, 8.f));
		});
	});
}

#endif
