#include "SkyMath.h"


namespace SkyMathPrivate
{
	// 1 at midsummer, -1 at midwinter, 0 at the equinoxes.
	float SummerAmount(float InYearFraction)
	{
		return FMath::Cos(UE_TWO_PI * (InYearFraction - SkyMath::MidsummerYearFraction));
	}

	float DaylightHours(const FSkySunPath& InPath, float InYearFraction)
	{
		// Clamped so there is always some day and some night, whatever the path's numbers say.
		return FMath::Clamp(InPath.MeanDaylightHours + InPath.DaylightSwingHours * SummerAmount(InYearFraction), 2.f, 22.f);
	}

	// Below this sun elevation (degrees) the night is complete; above the second one it is day.
	constexpr float NightFullElevation = -8.f;
	constexpr float NightStartElevation = 2.f;

	// Sun elevation band (degrees) where the key light passes from the moon to the sun.
	constexpr float KeyLightMoonElevation = -4.f;
	constexpr float KeyLightSunElevation = 4.f;

	// The lowest the key light may come, as the Z of a unit vector.
	constexpr float KeyLightMinZ = 0.3f;
}


float SkyMath::GetSunriseHour(const FSkySunPath& InPath, float InYearFraction)
{
	return InPath.SolarNoonHour - 0.5f * SkyMathPrivate::DaylightHours(InPath, InYearFraction);
}

float SkyMath::GetSunsetHour(const FSkySunPath& InPath, float InYearFraction)
{
	return InPath.SolarNoonHour + 0.5f * SkyMathPrivate::DaylightHours(InPath, InYearFraction);
}

float SkyMath::GetNoonElevation(const FSkySunPath& InPath, float InYearFraction)
{
	return FMath::Clamp(InPath.MeanNoonElevation + InPath.NoonElevationSwing * SkyMathPrivate::SummerAmount(InYearFraction), 1.f, 89.f);
}

float SkyMath::ToSolarHour(float InClockHour, float InSunriseHour, float InSunsetHour)
{
	const float Daylight = FMath::Max(InSunsetHour - InSunriseHour, UE_KINDA_SMALL_NUMBER);
	const float Hour = FarmCalendar::WrapHour(InClockHour);
	const float Sunrise = FarmCalendar::WrapHour(InSunriseHour);

	// Hours since sunrise, 0..24, so the night after midnight is not mistaken for the morning.
	const float SinceSunrise = FarmCalendar::WrapHour(Hour - Sunrise);
	if (SinceSunrise <= Daylight) return 6.f + 12.f * SinceSunrise / Daylight;

	const float Night = FMath::Max(24.f - Daylight, UE_KINDA_SMALL_NUMBER);
	return FarmCalendar::WrapHour(18.f + 12.f * (SinceSunrise - Daylight) / Night);
}

FVector SkyMath::ArcDirection(float InHourAngle, float InMaxElevation, float InNoonYaw)
{
	const float Elevation = InMaxElevation * FMath::Cos(InHourAngle);
	const float Yaw = InNoonYaw + FMath::RadiansToDegrees(InHourAngle);
	return FRotator(Elevation, Yaw, 0.f).Vector();
}

float SkyMath::SunHourAngle(float InSolarHour)
{
	return (InSolarHour - 12.f) / 24.f * UE_TWO_PI;
}

float SkyMath::MoonHourAngle(float InSolarHour, float InMoonPhase01)
{
	return SunHourAngle(InSolarHour) - UE_TWO_PI * InMoonPhase01;
}

float SkyMath::ElevationOf(const FVector& InDirection)
{
	return static_cast<float>(FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(InDirection.GetSafeNormal().Z, -1.0, 1.0))));
}

FSkyTime SkyMath::Evaluate(const FSkySunPath& InPath, int32 InDay, float InTimeOfDay01)
{
	FSkyTime Time;
	Time.Day = FMath::Max(1, InDay);
	Time.Season = FarmCalendar::GetSeason(Time.Day);
	Time.YearFraction = FarmCalendar::GetYearFraction(Time.Day, InTimeOfDay01);
	Time.ClockHour = FarmCalendar::ToClockHour(InTimeOfDay01);
	Time.SunriseHour = GetSunriseHour(InPath, Time.YearFraction);
	Time.SunsetHour = GetSunsetHour(InPath, Time.YearFraction);
	Time.SolarHour = ToSolarHour(Time.ClockHour, Time.SunriseHour, Time.SunsetHour);

	Time.SunDirection = ArcDirection(SunHourAngle(Time.SolarHour), GetNoonElevation(InPath, Time.YearFraction), InPath.NoonYaw);
	Time.SunElevation = ElevationOf(Time.SunDirection);

	Time.MoonPhase = FarmCalendar::GetMoonPhase01(Time.Day, InTimeOfDay01);
	Time.MoonIllumination = FarmCalendar::GetMoonIllumination(Time.MoonPhase);
	Time.MoonDirection = ArcDirection(MoonHourAngle(Time.SolarHour, Time.MoonPhase), InPath.MoonMaxElevation, InPath.NoonYaw);
	Time.MoonElevation = ElevationOf(Time.MoonDirection);
	return Time;
}

float SkyMath::GetNightAmount(const FSkyTime& InTime)
{
	return 1.f - FMath::SmoothStep(SkyMathPrivate::NightFullElevation, SkyMathPrivate::NightStartElevation, InTime.SunElevation);
}

FVector SkyMath::GetKeyLightDirection(const FSkyTime& InTime)
{
	const float SunWeight = FMath::SmoothStep(SkyMathPrivate::KeyLightMoonElevation, SkyMathPrivate::KeyLightSunElevation, InTime.SunElevation);
	FVector Direction = FMath::Lerp(InTime.MoonDirection, InTime.SunDirection, SunWeight);

	// Sun and moon nearly opposite (full moon at twilight) can cancel out: fall back to straight up.
	if (Direction.SizeSquared() < UE_KINDA_SMALL_NUMBER) Direction = FVector::UpVector;
	Direction.Normalize();

	if (Direction.Z < SkyMathPrivate::KeyLightMinZ)
	{
		const FVector Flat = FVector(Direction.X, Direction.Y, 0.f).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
		const float FlatLength = FMath::Sqrt(1.f - FMath::Square(SkyMathPrivate::KeyLightMinZ));
		Direction = Flat * FlatLength + FVector::UpVector * SkyMathPrivate::KeyLightMinZ;
	}
	return Direction;
}
