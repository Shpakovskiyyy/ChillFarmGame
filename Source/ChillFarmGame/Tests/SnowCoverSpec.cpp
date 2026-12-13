// Specs for snow buildup and melt (SnowRules). The weather and clock are the only inputs.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "SnowRules.h"
#include "TileTestUtils.h"


BEGIN_DEFINE_SPEC(FSnowCoverSpec, "ChillFarmGame.Sky.SnowCover", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FSnowCoverSpec)

void FSnowCoverSpec::Define()
{
	using namespace SnowRules;

	It("builds from bare at dawn to full four hours into a snow day", [this]()
	{
		constexpr auto Yesterday = EWeatherType::Clear;
		constexpr auto Today = EWeatherType::Snow;
		TestEqual(TEXT("At dawn"), GetCover(Yesterday, Today, 0.f), 0.f);
		TestEqual(TEXT("After two hours"), GetCover(Yesterday, Today, 2.f), 0.5f);
		TestEqual(TEXT("After four hours"), GetCover(Yesterday, Today, 4.f), 1.f);
		TestEqual(TEXT("After ten hours"), GetCover(Yesterday, Today, 10.f), 1.f);
	});

	It("melts in twelve hours on the next snow-free day", [this]()
	{
		constexpr auto Yesterday = EWeatherType::Snow;
		constexpr auto Today = EWeatherType::Clear;
		TestEqual(TEXT("At dawn"), GetCover(Yesterday, Today, 0.f), 1.f);
		TestEqual(TEXT("After six hours"), GetCover(Yesterday, Today, 6.f), 0.5f);
		TestEqual(TEXT("After twelve hours"), GetCover(Yesterday, Today, 12.f), 0.f);
		TestEqual(TEXT("After twenty hours"), GetCover(Yesterday, Today, 20.f), 0.f);
		TestEqual(TEXT("After six hours of a rain day"), GetCover(Yesterday, EWeatherType::Rain, 6.f), 0.5f);
	});

	It("uses the buildup curve on consecutive snow days", [this]()
	{
		TestEqual(TEXT("At dawn"), GetCover(EWeatherType::Snow, EWeatherType::Snow, 0.f), 0.f);
		TestEqual(TEXT("After two hours"), GetCover(EWeatherType::Snow, EWeatherType::Snow, 2.f), 0.5f);
	});

	It("has no cover when neither day has snow", [this]()
	{
		TestEqual(TEXT("Rain after cloudy weather"), GetCover(EWeatherType::Cloudy, EWeatherType::Rain, 6.f), 0.f);
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
