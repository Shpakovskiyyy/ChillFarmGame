#pragma once

#include "CoreMinimal.h"
#include "FarmCalendar.h"
#include "SkyMath.generated.h"


// How the sun and moon move over the year. Stylised, not astronomical: the numbers are picked for
// how the farm looks from the game camera.
USTRUCT(BlueprintType)
struct FSkySunPath
{
	GENERATED_BODY()

	// Clock hour of the middle of the daylight. Later than 12 so summer evenings stay light long.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sun", meta = (ClampMin = "8", ClampMax = "16"))
	float SolarNoonHour = 13.25f;

	// Hours of daylight at the equinoxes (middle of spring and of autumn).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sun", meta = (ClampMin = "4", ClampMax = "20"))
	float MeanDaylightHours = 12.f;

	// How many hours longer the midsummer day is than MeanDaylightHours (and the midwinter day shorter).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sun", meta = (ClampMin = "0", ClampMax = "8"))
	float DaylightSwingHours = 3.75f;

	// Sun height at noon on the equinoxes, in degrees.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sun", meta = (ClampMin = "5", ClampMax = "89"))
	float MeanNoonElevation = 42.f;

	// How much higher the midsummer noon sun is (and the midwinter one lower), in degrees.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sun", meta = (ClampMin = "0", ClampMax = "40"))
	float NoonElevationSwing = 14.f;

	// Highest moon, in degrees.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Moon", meta = (ClampMin = "5", ClampMax = "89"))
	float MoonMaxElevation = 50.f;

	// World yaw of the noon sun, in degrees. Sunrise is 90 degrees to one side of it, sunset to the other.
	// 145 keeps the noon light where GenerationTest's fixed sun was (D15), seen from the game camera.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sun")
	float NoonYaw = 145.f;
};


// Where the sun and moon are at one moment of the farm's calendar.
struct FSkyTime
{
	int32 Day = 1;
	EFarmSeason Season = EFarmSeason::Spring;
	float YearFraction = 0.f;

	// 6 to 26, see FarmCalendar::ToClockHour.
	float ClockHour = FarmCalendar::DayStartHour;

	// The clock hour stretched so sunrise is always 6, noon 12, sunset 18 and the middle of the night
	// 0 (24). The look curves are keyed on it, so one set of curves fits every season.
	float SolarHour = 6.f;

	float SunriseHour = 6.f;
	float SunsetHour = 18.f;

	// Unit vectors from the ground towards the sun and the moon. A light's forward vector is the negative.
	FVector SunDirection = FVector::UpVector;
	FVector MoonDirection = -FVector::UpVector;

	float SunElevation = 0.f;
	float MoonElevation = 0.f;

	float MoonPhase = 0.f;
	float MoonIllumination = 0.f;
};


namespace SkyMath
{
	// Day of the midsummer solstice as a year fraction: the middle of summer.
	inline constexpr float MidsummerYearFraction = 0.375f;

	// Clock hours of sunrise and sunset at this point of the year.
	CHILLFARMGAME_API float GetSunriseHour(const FSkySunPath& InPath, float InYearFraction);
	CHILLFARMGAME_API float GetSunsetHour(const FSkySunPath& InPath, float InYearFraction);

	// The sun's height at noon at this point of the year, in degrees.
	CHILLFARMGAME_API float GetNoonElevation(const FSkySunPath& InPath, float InYearFraction);

	// See FSkyTime::SolarHour. The clock hour may be past 24 (the night after midnight).
	CHILLFARMGAME_API float ToSolarHour(float InClockHour, float InSunriseHour, float InSunsetHour);

	// A point on a tilted arc across the sky, from its hour angle (0 at the top, -pi/2 rising,
	// +pi/2 setting), its highest elevation in degrees and the yaw of its top.
	CHILLFARMGAME_API FVector ArcDirection(float InHourAngle, float InMaxElevation, float InNoonYaw);

	// The sun's hour angle at a solar hour: 0 at noon, -pi/2 at sunrise, +pi/2 at sunset.
	CHILLFARMGAME_API float SunHourAngle(float InSolarHour);

	// The moon trails the sun by its phase: with the sun at new moon, opposite it at full moon, highest
	// at sunset at first quarter.
	CHILLFARMGAME_API float MoonHourAngle(float InSolarHour, float InMoonPhase01);

	// Elevation in degrees of a direction.
	CHILLFARMGAME_API float ElevationOf(const FVector& InDirection);

	// Everything above for one moment of the farm.
	CHILLFARMGAME_API FSkyTime Evaluate(const FSkySunPath& InPath, int32 InDay, float InTimeOfDay01);

	// How much of the night it is, 0 in daylight to 1 once the sun is well below the horizon.
	CHILLFARMGAME_API float GetNightAmount(const FSkyTime& InTime);

	// The direction the toon bands treat as the light: the sun by day, the moon by night, blended through
	// twilight so the bands do not jump. Never below the horizon: a light from underneath would flip
	// every top face into the mid tone at once.
	CHILLFARMGAME_API FVector GetKeyLightDirection(const FSkyTime& InTime);
}
