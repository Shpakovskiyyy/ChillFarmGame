// The temperature of a day and what it does to a crop.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Temperature.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FTemperatureSpec, "ChillFarmGame.Farming.Temperature", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FTemperatureSpec)

void FTemperatureSpec::Define()
{
	Describe("Temperature", [this]()
	{
		It("comes from the season and the weather", [this]()
		{
			TestEq(*this, TEXT("Spring cloudy"), Temperature::GetTemperature(EFarmSeason::Spring, EWeatherType::Cloudy, 0, 0), 12);
			TestEq(*this, TEXT("Summer clear"), Temperature::GetTemperature(EFarmSeason::Summer, EWeatherType::Clear, 0, 0), 26);
			TestEq(*this, TEXT("Autumn rain"), Temperature::GetTemperature(EFarmSeason::Autumn, EWeatherType::Rain, 0, 0), 9);
			TestEq(*this, TEXT("Winter storm"), Temperature::GetTemperature(EFarmSeason::Winter, EWeatherType::Storm, 0, 0), -5);
			TestEq(*this, TEXT("Winter snow freezes even on its warmest day"), Temperature::GetTemperature(EFarmSeason::Winter, EWeatherType::Snow, 0, Temperature::MaxVariation), -2);
		});

		It("is colder higher up and takes a limited variation", [this]()
		{
			TestEq(*this, TEXT("Height 4"), Temperature::GetTemperature(EFarmSeason::Spring, EWeatherType::Cloudy, 4, 0), 8);
			TestEq(*this, TEXT("Height below 0"), Temperature::GetTemperature(EFarmSeason::Spring, EWeatherType::Cloudy, -2, 0), 12);
			TestEq(*this, TEXT("Variation too high"), Temperature::GetTemperature(EFarmSeason::Spring, EWeatherType::Cloudy, 0, 10), 15);
			TestEq(*this, TEXT("Variation too low"), Temperature::GetTemperature(EFarmSeason::Spring, EWeatherType::Cloudy, 0, -10), 9);
		});
	});

	Describe("Crops", [this]()
	{
		It("grow best inside their range", [this]()
		{
			const FCropTemperatureRange Range;
			const auto Check = [this, &Range](int32 InTemperature, float InExpected)
			{
				TestEqual(FString::Printf(TEXT("%d degrees"), InTemperature), Temperature::GetGrowthFactor(InTemperature, Range), InExpected, 1.e-4f);
			};
			Check(5, 1.f);
			Check(30, 1.f);
			Check(4, 0.8f);
			Check(0, 0.f);
			Check(-10, 0.f);
			Check(32, 0.6f);
			Check(35, 0.f);
			Check(40, 0.f);
		});

		It("die of frost only when tender", [this]()
		{
			TestTrue(TEXT("Tender at 0"), Temperature::IsKilledByFrost(0, false));
			TestTrue(TEXT("Tender at -5"), Temperature::IsKilledByFrost(-5, false));
			TestFalse(TEXT("Tender at 1"), Temperature::IsKilledByFrost(1, false));
			TestFalse(TEXT("Hardy at -5"), Temperature::IsKilledByFrost(-5, true));
		});
	});

	Describe("Day variation", [this]()
	{
		It("stays within 3 degrees, reaches both ends and repeats", [this]()
		{
			bool bLowest = false;
			bool bHighest = false;
			for (int32 Day = 1; Day <= 200; ++Day)
			{
				const int32 Variation = Temperature::GetDayVariation(7, Day);
				TestTrue(TEXT("In range"), Variation >= -3 && Variation <= 3);
				TestEq(*this, TEXT("Same twice"), Temperature::GetDayVariation(7, Day), Variation);
				bLowest |= Variation == -3;
				bHighest |= Variation == 3;
			}
			TestTrue(TEXT("-3 occurs"), bLowest);
			TestTrue(TEXT("3 occurs"), bHighest);
		});
	});
}

#endif
