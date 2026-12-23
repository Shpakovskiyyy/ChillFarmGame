// Snow as a weather type, and each season's weather weights.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "FarmCalendar.h"
#include "SkyLookData.h"
#include "WeatherRules.h"

using namespace TileTestUtils;

namespace SnowWeatherSpecPrivate
{
	FWeatherWeights OnlyStormAndSnow(float InStorm, float InSnow)
	{
		FWeatherWeights Weights;
		Weights.Clear = 0.f;
		Weights.Cloudy = 0.f;
		Weights.Rain = 0.f;
		Weights.Storm = InStorm;
		Weights.Snow = InSnow;
		return Weights;
	}

	FDayWeather SnowDay()
	{
		FDayWeather Day;
		Day.Type = EWeatherType::Snow;
		return Day;
	}
}

using namespace SnowWeatherSpecPrivate;

BEGIN_DEFINE_SPEC(FSnowWeatherSpec, "ChillFarmGame.Weather.Snow", TileTestUtils::SpecFlags)
	void CheckWeights(const TCHAR* InWhat, const FWeatherWeights& InWeights, float InClear, float InCloudy, float InRain, float InStorm, float InSnow);
END_DEFINE_SPEC(FSnowWeatherSpec)

void FSnowWeatherSpec::CheckWeights(const TCHAR* InWhat, const FWeatherWeights& InWeights, float InClear, float InCloudy, float InRain, float InStorm, float InSnow)
{
	TestEqual(FString::Printf(TEXT("%s clear"), InWhat), InWeights.Clear, InClear);
	TestEqual(FString::Printf(TEXT("%s cloudy"), InWhat), InWeights.Cloudy, InCloudy);
	TestEqual(FString::Printf(TEXT("%s rain"), InWhat), InWeights.Rain, InRain);
	TestEqual(FString::Printf(TEXT("%s storm"), InWhat), InWeights.Storm, InStorm);
	TestEqual(FString::Printf(TEXT("%s snow"), InWhat), InWeights.Snow, InSnow);
}

void FSnowWeatherSpec::Define()
{
	Describe("Picking", [this]()
	{
		It("picks snow by its weight", [this]()
		{
			const FWeatherWeights Only = OnlyStormAndSnow(0.f, 1.f);
			TestTrue(TEXT("roll 0"), WeatherRules::Pick(Only, 0.f) == EWeatherType::Snow);
			TestTrue(TEXT("roll 0.5"), WeatherRules::Pick(Only, 0.5f) == EWeatherType::Snow);
			TestTrue(TEXT("roll 1"), WeatherRules::Pick(Only, 1.f) == EWeatherType::Snow);

			const FWeatherWeights Both = OnlyStormAndSnow(1.f, 1.f);
			TestTrue(TEXT("storm half"), WeatherRules::Pick(Both, 0.25f) == EWeatherType::Storm);
			TestTrue(TEXT("snow half"), WeatherRules::Pick(Both, 0.75f) == EWeatherType::Snow);
			TestTrue(TEXT("end"), WeatherRules::Pick(Both, 1.f) == EWeatherType::Snow);
		});

		It("never picks snow with the default weights", [this]()
		{
			const FWeatherWeights Weights;
			TestEqual(TEXT("default weight"), Weights.Snow, 0.f);
			TestFalse(TEXT("roll of 1"), WeatherRules::Pick(Weights, 1.f) == EWeatherType::Snow);
		});
	});

	Describe("A snow day", [this]()
	{
		It("is not wet and is called Snow", [this]()
		{
			TestFalse(TEXT("wet"), WeatherRules::IsWet(EWeatherType::Snow));
			TestEqual(TEXT("name"), WeatherRules::GetName(EWeatherType::Snow).ToString(), FString(TEXT("Snow")));
			TestEqual(TEXT("day"), WeatherRules::DescribeDay(SnowDay()).ToString(), FString(TEXT("Snow")));
		});

		It("snows from dawn to night without rain, wetness or puddles", [this]()
		{
			for (const float Time : { 0.f, 0.5f, 1.f })
			{
				const FWeatherNow Now = WeatherRules::GetWeatherAt(SnowDay(), Time);
				TestTrue(TEXT("snowing"), Now.To == EWeatherType::Snow && Now.From == EWeatherType::Snow);
				TestFalse(TEXT("raining"), Now.bRaining);
				TestEqual(TEXT("wetness"), WeatherRules::GetWetness(SnowDay(), SnowDay(), Time), 0.f);
				TestEqual(TEXT("puddles"), WeatherRules::GetPuddleLevel(SnowDay(), SnowDay(), Time), 0.f);
			}
		});
	});

	Describe("Seasons", [this]()
	{
		It("has its own weights per season, with snow in winter only", [this]()
		{
			CheckWeights(TEXT("Spring"), WeatherRules::GetSeasonWeights(EFarmSeason::Spring), 45.f, 25.f, 25.f, 5.f, 0.f);
			CheckWeights(TEXT("Summer"), WeatherRules::GetSeasonWeights(EFarmSeason::Summer), 65.f, 15.f, 10.f, 10.f, 0.f);
			CheckWeights(TEXT("Autumn"), WeatherRules::GetSeasonWeights(EFarmSeason::Autumn), 30.f, 35.f, 30.f, 5.f, 0.f);
			CheckWeights(TEXT("Winter"), WeatherRules::GetSeasonWeights(EFarmSeason::Winter), 40.f, 35.f, 5.f, 0.f, 20.f);
		});
	});

	Describe("Sky", [this]()
	{
		It("has a default look for snow", [this]()
		{
			const FWeatherLook Look = GetDefault<USkyLookData>()->GetWeatherLook(EWeatherType::Snow);
			TestEqual(TEXT("cover"), Look.CloudCover, 0.85f);
			TestEqual(TEXT("wind"), Look.WindSpeed, 1.f);
			TestEqual(TEXT("light"), Look.LightScale, 0.65f);
			TestEqual(TEXT("grey"), Look.Desaturation, 0.4f);
			TestEqual(TEXT("fog"), Look.FogScale, 1.8f);
			TestEqual(TEXT("pale fog"), Look.FogPaleness, 0.6f);
			TestEqual(TEXT("rain"), Look.RainAmount, 0.f);
			TestEqual(TEXT("snowfall"), Look.SnowAmount, 1.f);
			TestEqual(TEXT("lightning"), Look.LightningPerMinute, 0.f);
		});
	});
}

#endif
