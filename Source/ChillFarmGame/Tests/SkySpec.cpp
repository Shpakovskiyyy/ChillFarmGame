// Specs for the farm's calendar and the sky's sun and moon: clock hours, seasons, sunrise and sunset,
// the sun's and moon's paths, the moon's phase and the default look. All pure: no world, no actor.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "FarmCalendar.h"
#include "SkyLookData.h"
#include "SkyMath.h"

namespace SkySpecPrivate
{
	// Time of day (0..1) at which the clock shows this hour (6..26).
	float AtClockHour(float InHour)
	{
		return (InHour - FarmCalendar::DayStartHour) / (FarmCalendar::DayEndHour - FarmCalendar::DayStartHour);
	}

	// A day in the middle of each season.
	constexpr int32 MidSpring = 15;
	constexpr int32 MidSummer = FarmCalendar::DaysPerSeason + 15;
	constexpr int32 MidWinter = 3 * FarmCalendar::DaysPerSeason + 15;

	// Brightness of a colour, for "warmer" and "bluer" checks.
	float BlueShare(const FLinearColor& InColor)
	{
		return InColor.B / FMath::Max(InColor.R + InColor.G + InColor.B, UE_KINDA_SMALL_NUMBER);
	}

	float RedShare(const FLinearColor& InColor)
	{
		return InColor.R / FMath::Max(InColor.R + InColor.G + InColor.B, UE_KINDA_SMALL_NUMBER);
	}

	// First day from InFrom on whose morning the moon phase is closest to InPhase.
	int32 FindDayWithPhase(float InPhase, int32 InFrom = 1)
	{
		int32 Best = InFrom;
		auto BestDistance = 1.f;
		for (int32 Day = InFrom; Day < InFrom + 30; ++Day)
		{
			const float Phase = FarmCalendar::GetMoonPhase01(Day, AtClockHour(24.f));
			const float Distance = FMath::Min(FMath::Abs(Phase - InPhase), 1.f - FMath::Abs(Phase - InPhase));
			if (!(Distance < BestDistance)) continue;

			BestDistance = Distance;
			Best = Day;
		}
		return Best;
	}
}

using namespace SkySpecPrivate;

BEGIN_DEFINE_SPEC(FSkySpec, "ChillFarmGame.Sky", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FSkySpec)

void FSkySpec::Define()
{
	Describe("Calendar", [this]()
	{
		It("maps the day from 6:00 to 2:00 the next night", [this]()
		{
			TestNearlyEqual(TEXT("start"), FarmCalendar::ToClockHour(0.f), 6.f, 0.001f);
			TestNearlyEqual(TEXT("middle"), FarmCalendar::ToClockHour(0.5f), 16.f, 0.001f);
			TestNearlyEqual(TEXT("end"), FarmCalendar::ToClockHour(1.f), 26.f, 0.001f);
			TestNearlyEqual(TEXT("past the end is clamped"), FarmCalendar::ToClockHour(1.5f), 26.f, 0.001f);
			TestNearlyEqual(TEXT("2:00 shows as 2"), FarmCalendar::WrapHour(26.f), 2.f, 0.001f);
		});

		It("starts in spring and turns the seasons every 28 days", [this]()
		{
			TestTrue(TEXT("day 1 is spring"), FarmCalendar::GetSeason(1) == EFarmSeason::Spring);
			TestTrue(TEXT("day 28 is still spring"), FarmCalendar::GetSeason(28) == EFarmSeason::Spring);
			TestTrue(TEXT("day 29 is summer"), FarmCalendar::GetSeason(29) == EFarmSeason::Summer);
			TestTrue(TEXT("day 85 is winter"), FarmCalendar::GetSeason(85) == EFarmSeason::Winter);
			TestTrue(TEXT("day 113 is spring again"), FarmCalendar::GetSeason(113) == EFarmSeason::Spring);
			TestEqual(TEXT("day of season"), FarmCalendar::GetDayOfSeason(29), 1);
			TestEqual(TEXT("second year"), FarmCalendar::GetYear(113), 2);
			TestNearlyEqual(TEXT("year fraction wraps"), FarmCalendar::GetYearFraction(113, 0.f), 0.f, 0.001f);
		});

		It("goes through the moon's phases in about 29.5 days", [this]()
		{
			const float Start = FarmCalendar::GetMoonPhase01(1, 0.f);
			TestNearlyEqual(TEXT("first morning"), Start, FarmCalendar::FirstMorningMoonPhase, 0.001f);
			const float NextMonth = FarmCalendar::GetMoonPhase01(1 + 29, 0.5f);
			TestNearlyEqual(TEXT("one lunar month later"), NextMonth, Start, 0.02f);
			TestNearlyEqual(TEXT("new moon is dark"), FarmCalendar::GetMoonIllumination(0.f), 0.f, 0.001f);
			TestNearlyEqual(TEXT("full moon is lit"), FarmCalendar::GetMoonIllumination(0.5f), 1.f, 0.001f);
			TestNearlyEqual(TEXT("quarter is half lit"), FarmCalendar::GetMoonIllumination(0.25f), 0.5f, 0.001f);
		});
	});

	Describe("Sun path", [this]()
	{
		const FSkySunPath Path;

		It("rises earlier and sets later in summer than in winter", [this, Path]()
		{
			const float Summer = FarmCalendar::GetYearFraction(MidSummer, 0.5f);
			const float Winter = FarmCalendar::GetYearFraction(MidWinter, 0.5f);
			TestTrue(TEXT("summer sunrise earlier"), SkyMath::GetSunriseHour(Path, Summer) < SkyMath::GetSunriseHour(Path, Winter));
			TestTrue(TEXT("summer sunset later"), SkyMath::GetSunsetHour(Path, Summer) > SkyMath::GetSunsetHour(Path, Winter));
			TestTrue(TEXT("summer noon higher"), SkyMath::GetNoonElevation(Path, Summer) > SkyMath::GetNoonElevation(Path, Winter));
			TestTrue(TEXT("winter mornings start dark"), SkyMath::GetSunriseHour(Path, Winter) > FarmCalendar::DayStartHour);
			TestTrue(TEXT("summer sun up when the day starts"), SkyMath::GetSunriseHour(Path, Summer) < FarmCalendar::DayStartHour);
			TestTrue(TEXT("summer sunset after 20:00"), SkyMath::GetSunsetHour(Path, Summer) > 20.f);
			TestTrue(TEXT("winter sunset before 18:00"), SkyMath::GetSunsetHour(Path, Winter) < 18.f);
		});

		It("stretches the clock so sunrise is 6, noon 12 and sunset 18", [this]()
		{
			const auto Sunrise = 8.5f;
			const auto Sunset = 17.5f;
			TestNearlyEqual(TEXT("sunrise"), SkyMath::ToSolarHour(Sunrise, Sunrise, Sunset), 6.f, 0.001f);
			TestNearlyEqual(TEXT("noon"), SkyMath::ToSolarHour(13.f, Sunrise, Sunset), 12.f, 0.001f);
			TestNearlyEqual(TEXT("sunset"), SkyMath::ToSolarHour(Sunset, Sunrise, Sunset), 18.f, 0.001f);
			TestNearlyEqual(TEXT("middle of the night"), SkyMath::ToSolarHour(25.f, Sunrise, Sunset), 0.f, 0.001f);
			const float BeforeDawn = SkyMath::ToSolarHour(6.f, Sunrise, Sunset);
			TestTrue(TEXT("6:00 before a late sunrise is still night"), BeforeDawn > 0.f && BeforeDawn < 6.f);
		});

		It("puts the sun on the horizon at sunrise and sunset, highest at noon, below at night", [this, Path]()
		{
			const auto Dawn = SkyMath::Evaluate(Path, MidSpring, AtClockHour(SkyMath::GetSunriseHour(Path, FarmCalendar::GetYearFraction(MidSpring, 0.f))));
			const auto Noon = SkyMath::Evaluate(Path, MidSpring, AtClockHour(Path.SolarNoonHour));
			const auto Night = SkyMath::Evaluate(Path, MidSpring, AtClockHour(25.f));

			TestNearlyEqual(TEXT("dawn elevation"), Dawn.SunElevation, 0.f, 1.f);
			TestTrue(TEXT("noon is the top"), Noon.SunElevation > 30.f);
			TestTrue(TEXT("night is below"), Night.SunElevation < -20.f);
			TestNearlyEqual(TEXT("noon yaw"), static_cast<float>(Noon.SunDirection.Rotation().Yaw), Path.NoonYaw, 2.f);

			const auto Flat = FVector(Dawn.SunDirection.X, Dawn.SunDirection.Y, 0.f).GetSafeNormal();
			const auto NoonFlat = FVector(Noon.SunDirection.X, Noon.SunDirection.Y, 0.f).GetSafeNormal();
			TestNearlyEqual(TEXT("rises to the side of noon"), static_cast<float>(FVector::DotProduct(Flat, NoonFlat)), 0.f, 0.05f);
		});

		It("keeps the full moon opposite the sun and the new moon with it", [this, Path]()
		{
			const FVector Sun = SkyMath::ArcDirection(SkyMath::SunHourAngle(0.f), 40.f, 0.f);
			const FVector Full = SkyMath::ArcDirection(SkyMath::MoonHourAngle(0.f, 0.5f), 40.f, 0.f);
			const FVector New = SkyMath::ArcDirection(SkyMath::MoonHourAngle(0.f, 0.f), 40.f, 0.f);
			TestTrue(TEXT("full moon up at midnight"), Full.Z > 0.5);
			TestTrue(TEXT("new moon down at midnight"), New.Z < -0.5);
			TestTrue(TEXT("full moon opposite the sun"), FVector::DotProduct(Sun, Full) < -0.9);

			const float FirstQuarterAtSunset = SkyMath::ElevationOf(SkyMath::ArcDirection(SkyMath::MoonHourAngle(18.f, 0.25f), 40.f, 0.f));
			TestNearlyEqual(TEXT("first quarter highest at sunset"), FirstQuarterAtSunset, 40.f, 0.5f);
		});

		It("blends the key light from the moon to the sun and keeps it above the horizon", [this, Path]()
		{
			const auto Noon = SkyMath::Evaluate(Path, MidSpring, AtClockHour(Path.SolarNoonHour));
			TestTrue(TEXT("noon key is the sun"), FVector::DotProduct(SkyMath::GetKeyLightDirection(Noon), Noon.SunDirection) > 0.999);

			for (auto Hour = 6.f; Hour <= 26.f; Hour += 0.25f)
			{
				const auto Time = SkyMath::Evaluate(Path, MidWinter, AtClockHour(Hour));
				const FVector Key = SkyMath::GetKeyLightDirection(Time);
				if (!TestTrue(FString::Printf(TEXT("key light above the horizon at %.2f"), Hour), Key.Z >= 0.29 && Key.IsNormalized())) break;
			}

			TestNearlyEqual(TEXT("noon is day"), SkyMath::GetNightAmount(Noon), 0.f, 0.001f);
			TestNearlyEqual(TEXT("midnight is night"), SkyMath::GetNightAmount(SkyMath::Evaluate(Path, MidSpring, AtClockHour(25.f))), 1.f, 0.001f);
		});
	});

	Describe("Default look", [this]()
	{
		It("lights the day, darkens the night and tints the shadows by the hour", [this]()
		{
			const auto& Look = *GetDefault<USkyLookData>();
			const auto Noon = Look.SampleCurves(12.f);
			const auto Dusk = Look.SampleCurves(18.f);
			const auto Night = Look.SampleCurves(0.f);

			TestTrue(TEXT("sun at noon"), Noon.SunIntensity > 6.f);
			TestNearlyEqual(TEXT("no sun at midnight"), Night.SunIntensity, 0.f, 0.001f);
			TestTrue(TEXT("moonlight only at night"), Night.MoonIntensity > 0.f && Noon.MoonIntensity < 0.001f);
			TestTrue(TEXT("darker ambient at night"), Night.SkyLightIntensity < 0.5f * Noon.SkyLightIntensity);
			TestTrue(TEXT("exposure lifts the night"), Night.ExposureBias > Noon.ExposureBias);
			TestTrue(TEXT("night lit band much darker"), Night.LitTint.GetLuminance() < 0.2f * Noon.LitTint.GetLuminance());
			TestTrue(TEXT("lit band brighter than the shadow"), Noon.LitTint.GetLuminance() > Noon.ShadowTint.GetLuminance());
			TestTrue(TEXT("rose shadows at dusk"), RedShare(Dusk.ShadowTint) > RedShare(Noon.ShadowTint));
			TestTrue(TEXT("blue shadows at night"), BlueShare(Night.ShadowTint) > BlueShare(Noon.ShadowTint));
			TestTrue(TEXT("but grey stone stays grey"), BlueShare(Night.ShadowTint) < 0.6f && BlueShare(Night.LitTint) < 0.6f);
			TestTrue(TEXT("night wraps around"), FMath::IsNearlyEqual(Look.SampleCurves(0.f).SkyLightIntensity, Look.SampleCurves(24.f).SkyLightIntensity, 0.001f));

			for (auto Hour = 0.f; Hour <= 24.f; Hour += 0.1f)
			{
				const auto Sample = Look.SampleCurves(Hour);
				if (!TestTrue(FString::Printf(TEXT("no negative light at %.1f"), Hour), Sample.SunIntensity >= 0.f && Sample.MoonIntensity >= 0.f)) break;
			}
		});

		It("gives a full moon night more light than a new moon night", [this]()
		{
			const auto& Look = *GetDefault<USkyLookData>();
			const int32 FullDay = FindDayWithPhase(0.5f);
			const int32 NewDay = FindDayWithPhase(0.f);
			const auto Full = Look.Sample(SkyMath::Evaluate(Look.SunPath, FullDay, AtClockHour(24.f)));
			const auto New = Look.Sample(SkyMath::Evaluate(Look.SunPath, NewDay, AtClockHour(24.f)));

			TestTrue(TEXT("full moon lights the farm"), Full.MoonIntensity > 0.3f);
			TestTrue(TEXT("new moon barely does"), New.MoonIntensity < 0.1f * Full.MoonIntensity + 0.001f);
			TestTrue(TEXT("darker ambient at new moon"), New.SkyLightIntensity < Full.SkyLightIntensity);
			TestTrue(TEXT("darker toon bands at new moon"), New.LitTint.GetLuminance() < Full.LitTint.GetLuminance());
		});
	});
}

#endif
