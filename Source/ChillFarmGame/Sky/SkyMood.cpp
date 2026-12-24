#include "SkyMood.h"

#include "Aurora.h"
#include "Dew.h"
#include "LeafFall.h"
#include "MorningFog.h"
#include "Rainbow.h"
#include "WildlifeRules.h"


FSkyMood SkyMood::Get(const FSkyMoodSources& InSources)
{
	FSkyMood Mood;
	// Rain has a grey haze of its own and washes the air clear.
	if (!InSources.bRaining) Mood.Fog = MorningFog::GetStrength(InSources.ClockHour, InSources.bRainedYesterday, InSources.Season);

	const auto bFrozen = InSources.Temperature <= 0 || InSources.SnowCover > 0.f;
	if (!bFrozen) Mood.Dew = Dew::Strength(InSources.ClockHour, InSources.bRainedYesterday);

	// Midsummer evenings are light until nine: fireflies wait for the dark, whatever the clock says.
	if (WildlifeRules::IsActive(ECreature::Firefly, InSources.Season, InSources.ClockHour, InSources.bRaining))
	{
		Mood.Fireflies = FMath::RoundToInt32(FMath::Clamp(InSources.Night, 0.f, 1.f) * MaxFireflies);
	}
	if (InSources.Season == EFarmSeason::Autumn) Mood.Leaves = FMath::RoundToInt32(LeafFall::Amount(InSources.DayOfSeason) * MaxLeaves);
	if (WildlifeRules::IsActive(ECreature::Butterfly, InSources.Season, InSources.ClockHour, InSources.bRaining)) Mood.Butterflies = MaxButterflies;

	const auto Night = FMath::Clamp(InSources.Night, 0.f, 1.f);
	const auto Hour = FarmCalendar::WrapHour(InSources.ClockHour);
	Mood.Aurora = Aurora::Strength(static_cast<int32>(InSources.Season), Hour, InSources.bClearSky) * Night;
	if (!InSources.bRaining && Rainbow::IsVisible(InSources.Yesterday, InSources.Today, Hour)) Mood.Rainbow = 1.f - Night;
	return Mood;
}

float SkyMood::GetFireflyGlow(float InSeconds, float InPhase)
{
	constexpr float BlinkSpeed = 1.7f;
	// Dark for about half of the time.
	return FMath::Max(FMath::Sin(InSeconds * BlinkSpeed + InPhase), 0.f);
}

FSmokePuff SkyMood::GetPuff(int32 InPuff, float InSeconds, float InAmount, const FVector2D& InWind)
{
	constexpr float RiseSeconds = 8.f;
	// High enough that the puffs stay apart instead of melting into one cone.
	constexpr double RiseHeight = 480.0;
	constexpr double DriftPerWind = 130.0;
	constexpr float FullScale = 0.7f;

	const auto Age = FMath::Frac(InSeconds / RiseSeconds + static_cast<float>(InPuff) / PuffsPerChimney);
	FSmokePuff Puff;
	const auto Drift = InWind * (DriftPerWind * Age * Age);
	Puff.Offset = FVector(Drift.X, Drift.Y, RiseHeight * Age);
	// Swells as it rises and is gone at the top, so it needs no see-through material.
	Puff.Scale = FMath::Clamp(InAmount, 0.f, 1.f) * FullScale * FMath::Sqrt(FMath::Max(FMath::Sin(UE_PI * Age), 0.f));
	return Puff;
}
