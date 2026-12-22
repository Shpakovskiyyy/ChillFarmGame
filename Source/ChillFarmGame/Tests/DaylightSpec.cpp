// The length of a day per season.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Daylight.h"

using namespace TileTestUtils;

namespace DaylightSpecPrivate
{
	constexpr float HourTolerance = 0.001f;

	bool Near(float InActual, float InExpected)
	{
		return FMath::IsNearlyEqual(InActual, InExpected, HourTolerance);
	}
}

BEGIN_DEFINE_SPEC(FDaylightSpec, "ChillFarmGame.Sky.Daylight", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FDaylightSpec)

void FDaylightSpec::Define()
{
	using namespace DaylightSpecPrivate;

	Describe("Sunrise and sunset", [this]()
	{
		It("gives the season's sunrise and sunset", [this]()
		{
			TestTrue(TEXT("SunriseHour(Spring) = 6"), Near(Daylight::SunriseHour(EFarmSeason::Spring), 6.f));
			TestTrue(TEXT("SunriseHour(Summer) = 5"), Near(Daylight::SunriseHour(EFarmSeason::Summer), 5.f));
			TestTrue(TEXT("SunriseHour(Autumn) = 6.5"), Near(Daylight::SunriseHour(EFarmSeason::Autumn), 6.5f));
			TestTrue(TEXT("SunriseHour(Winter) = 7.5"), Near(Daylight::SunriseHour(EFarmSeason::Winter), 7.5f));

			TestTrue(TEXT("SunsetHour(Spring) = 19"), Near(Daylight::SunsetHour(EFarmSeason::Spring), 19.f));
			TestTrue(TEXT("SunsetHour(Summer) = 21"), Near(Daylight::SunsetHour(EFarmSeason::Summer), 21.f));
			TestTrue(TEXT("SunsetHour(Autumn) = 18"), Near(Daylight::SunsetHour(EFarmSeason::Autumn), 18.f));
			TestTrue(TEXT("SunsetHour(Winter) = 16.5"), Near(Daylight::SunsetHour(EFarmSeason::Winter), 16.5f));
		});
	});

	Describe("DaylightHours", [this]()
	{
		It("is sunset minus sunrise for each season", [this]()
		{
			TestTrue(TEXT("Spring 13"), Near(Daylight::DaylightHours(EFarmSeason::Spring), 13.f));
			TestTrue(TEXT("Summer 16"), Near(Daylight::DaylightHours(EFarmSeason::Summer), 16.f));
			TestTrue(TEXT("Autumn 11.5"), Near(Daylight::DaylightHours(EFarmSeason::Autumn), 11.5f));
			TestTrue(TEXT("Winter 9"), Near(Daylight::DaylightHours(EFarmSeason::Winter), 9.f));
		});
	});

	Describe("IsDaytime", [this]()
	{
		It("includes sunrise and excludes sunset", [this]()
		{
			TestEq(*this, TEXT("(5.0, Summer)"), Daylight::IsDaytime(5.f, EFarmSeason::Summer), true);
			TestEq(*this, TEXT("(4.99, Summer)"), Daylight::IsDaytime(4.99f, EFarmSeason::Summer), false);
			TestEq(*this, TEXT("(21.0, Summer)"), Daylight::IsDaytime(21.f, EFarmSeason::Summer), false);
			TestEq(*this, TEXT("(12, Winter)"), Daylight::IsDaytime(12.f, EFarmSeason::Winter), true);
			TestEq(*this, TEXT("(16.5, Winter)"), Daylight::IsDaytime(16.5f, EFarmSeason::Winter), false);
		});

		It("wraps the hour around 24", [this]()
		{
			TestEq(*this, TEXT("(25, Spring)"), Daylight::IsDaytime(25.f, EFarmSeason::Spring), false);
			TestEq(*this, TEXT("(30, Spring)"), Daylight::IsDaytime(30.f, EFarmSeason::Spring), true);
		});
	});
}

#endif
