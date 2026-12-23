#include "WeatherRules.h"

#include "FarmCalendar.h"

#define LOCTEXT_NAMESPACE "WeatherRules"


namespace WeatherRulesPrivate
{
	// One salt per independent roll of a day.
	constexpr uint32 TypeSalt = 0x5EA7u;
	constexpr uint32 RainAtDawnSalt = 0xDA3Cu;
	constexpr uint32 RainStartSalt = 0x5747u;
	constexpr uint32 WindSalt = 0x3A1Du;
	constexpr uint32 WindStrengthSalt = 0x91D5u;
	constexpr uint32 CloudinessSalt = 0xC10Du;

	// MurmurHash3's finaliser: every input bit affects every output bit, so day 5 and day 6 roll
	// unrelated numbers.
	uint32 Mix(uint32 InValue)
	{
		InValue ^= InValue >> 16;
		InValue *= 0x85EBCA6Bu;
		InValue ^= InValue >> 13;
		InValue *= 0xC2B2AE35u;
		InValue ^= InValue >> 16;
		return InValue;
	}
}


float WeatherRules::Roll01(int32 InSeed, int32 InDay, uint32 InSalt)
{
	using namespace WeatherRulesPrivate;
	const uint32 Hash = Mix(Mix(Mix(static_cast<uint32>(InSeed)) ^ static_cast<uint32>(InDay)) ^ InSalt);
	// 24 bits fit a float exactly, so the roll is evenly spread over [0, 1).
	return static_cast<float>(Hash >> 8) / 16777216.f;
}

EWeatherType WeatherRules::Pick(const FWeatherWeights& InWeights, float InRoll01)
{
	const float Weights[] = {
		FMath::Max(0.f, InWeights.Clear), FMath::Max(0.f, InWeights.Cloudy),
		FMath::Max(0.f, InWeights.Rain), FMath::Max(0.f, InWeights.Storm), FMath::Max(0.f, InWeights.Snow)};
	const EWeatherType Types[] = {EWeatherType::Clear, EWeatherType::Cloudy, EWeatherType::Rain, EWeatherType::Storm, EWeatherType::Snow};

	auto Total = 0.f;
	for (const float Weight : Weights) Total += Weight;
	if (Total <= 0.f) return EWeatherType::Clear;

	auto Threshold = FMath::Clamp(InRoll01, 0.f, 1.f) * Total;
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Types); ++Index)
	{
		if (Threshold < Weights[Index]) return Types[Index];
		Threshold -= Weights[Index];
	}
	// A roll of exactly 1 lands past the end: the last weather with any weight.
	for (int32 Index = UE_ARRAY_COUNT(Types) - 1; Index >= 0; --Index) if (Weights[Index] > 0.f) return Types[Index];
	return EWeatherType::Clear;
}

FWeatherWeights WeatherRules::GetSeasonWeights(EFarmSeason InSeason)
{
	FWeatherWeights Weights;
	switch (InSeason)
	{
	case EFarmSeason::Spring: return {45.f, 25.f, 25.f, 5.f, 0.f};
	case EFarmSeason::Summer: return {65.f, 15.f, 10.f, 10.f, 0.f};
	case EFarmSeason::Autumn: return {30.f, 35.f, 30.f, 5.f, 0.f};
	case EFarmSeason::Winter: return {40.f, 35.f, 5.f, 0.f, 20.f};
	}
	return Weights;
}

FDayWeather WeatherRules::GetWeatherForDay(int32 InSeed, int32 InDay, const FWeatherWeights& InWeights)
{
	using namespace WeatherRulesPrivate;

	FDayWeather Weather;
	Weather.Type = Pick(InWeights, Roll01(InSeed, InDay, TypeSalt));
	Weather.WindYaw = 360.f * Roll01(InSeed, InDay, WindSalt);
	Weather.WindStrength = FMath::Lerp(MinDayWindStrength, MaxDayWindStrength, FMath::Square(Roll01(InSeed, InDay, WindStrengthSalt)));
	if (Weather.Type == EWeatherType::Clear)
	{
		const auto Roll = Roll01(InSeed, InDay, CloudinessSalt);
		Weather.Cloudiness = Roll < SunnyShare ? 0.f
			: FMath::GetMappedRangeValueClamped(FVector2f(SunnyShare, 1.f), FVector2f(MinDayCloudiness, MaxDayCloudiness), Roll);
	}
	if (IsWet(Weather.Type))
	{
		const auto bAtDawn = Roll01(InSeed, InDay, RainAtDawnSalt) < RainAtDawnChance;
		Weather.RainStart01 = bAtDawn ? 0.f : FMath::Lerp(EarliestRainStart01, LatestRainStart01, Roll01(InSeed, InDay, RainStartSalt));
	}
	return Weather;
}

FWeatherNow WeatherRules::GetWeatherAt(const FDayWeather& InDay, float InTimeOfDay01)
{
	FWeatherNow Now;
	Now.Cloudiness = InDay.Cloudiness;
	if (!IsWet(InDay.Type))
	{
		Now.From = Now.To = InDay.Type;
		return Now;
	}

	// A wet day is cloudy until its rain begins, then turns over a short transition. It rains until the
	// end of the day; the night dries the land as on any other day.
	Now.From = EWeatherType::Cloudy;
	Now.To = InDay.Type;
	Now.bRaining = InTimeOfDay01 >= InDay.RainStart01;
	Now.Blend = Now.bRaining ? FMath::Clamp((InTimeOfDay01 - InDay.RainStart01) / TransitionDays, 0.f, 1.f) : 0.f;
	return Now;
}

float WeatherRules::GetWetness(const FDayWeather& InYesterday, const FDayWeather& InToday, float InTimeOfDay01)
{
	// Yesterday's rain lasted until the night, so the morning after starts soaked and dries out.
	const auto Drying = IsWet(InYesterday.Type) ? FMath::Clamp(1.f - InTimeOfDay01 / DryDays, 0.f, 1.f) : 0.f;
	const auto Soaking = IsWet(InToday.Type) ? FMath::Clamp((InTimeOfDay01 - InToday.RainStart01) / WetRampDays, 0.f, 1.f) : 0.f;
	return FMath::Max(Drying, Soaking);
}

float WeatherRules::GetPuddleLevel(const FDayWeather& InYesterday, const FDayWeather& InToday, float InTimeOfDay01)
{
	const auto Peak = [](const FDayWeather& InDay)
	{
		return InDay.Type == EWeatherType::Storm ? StormPuddleLevel : IsWet(InDay.Type) ? RainPuddleLevel : 0.f;
	};
	const auto FillShare = [](const FDayWeather& InDay, float InTime01)
	{
		return FMath::Clamp((InTime01 - InDay.RainStart01) / PuddleFillDays, 0.f, 1.f);
	};

	// Yesterday's rain lasted until the night, so the morning starts as full as it left them and dries.
	const auto LeftOver = Peak(InYesterday) * FillShare(InYesterday, 1.f);
	const auto Drying = [LeftOver](float InTime01) { return LeftOver * FMath::Clamp(1.f - InTime01 / PuddleDryDays, 0.f, 1.f); };

	// Once today's rain begins they go from wherever they were towards today's level.
	if (!IsWet(InToday.Type) || InTimeOfDay01 < InToday.RainStart01) return Drying(InTimeOfDay01);
	return FMath::Lerp(Drying(InToday.RainStart01), Peak(InToday), FillShare(InToday, InTimeOfDay01));
}

bool WeatherRules::IsWet(EWeatherType InType)
{
	return InType == EWeatherType::Rain || InType == EWeatherType::Storm;
}

bool WeatherRules::IsSunny(EWeatherType InType, float InCloudiness)
{
	return InType == EWeatherType::Clear && InCloudiness <= 0.f;
}

FText WeatherRules::GetName(EWeatherType InType)
{
	switch (InType)
	{
	case EWeatherType::Clear: return LOCTEXT("Clear", "Clear");
	case EWeatherType::Cloudy: return LOCTEXT("Cloudy", "Cloudy");
	case EWeatherType::Rain: return LOCTEXT("Rain", "Rain");
	case EWeatherType::Storm: return LOCTEXT("Storm", "Storm");
	case EWeatherType::Snow: return LOCTEXT("Snow", "Snow");
	}
	return FText::GetEmpty();
}

FText WeatherRules::DescribeDay(const FDayWeather& InDay)
{
	if (IsSunny(InDay.Type, InDay.Cloudiness)) return LOCTEXT("Sunny", "Sunny");
	if (!IsWet(InDay.Type)) return GetName(InDay.Type);
	if (InDay.RainStart01 <= 0.f) return FText::Format(LOCTEXT("WetAllDay", "{0} all day"), GetName(InDay.Type));

	// Rounded to the minute, so 14:29.9999 from float maths reads 14:30.
	const int32 Minutes = FMath::RoundToInt32(FarmCalendar::WrapHour(FarmCalendar::ToClockHour(InDay.RainStart01)) * 60.f) % (24 * 60);
	const auto Time = FText::FromString(FString::Printf(TEXT("%02d:%02d"), Minutes / 60, Minutes % 60));
	return FText::Format(LOCTEXT("WetFrom", "{0} from {1}"), GetName(InDay.Type), Time);
}

FText WeatherRules::DescribeNow(const FWeatherNow& InNow)
{
	const auto Type = InNow.Blend >= 0.5f ? InNow.To : InNow.From;
	return IsSunny(Type, InNow.Cloudiness) ? LOCTEXT("Sunny", "Sunny") : GetName(Type);
}

#undef LOCTEXT_NAMESPACE
