#include "NightFrost.h"

#include "FrostRisk.h"
#include "SeasonEnd.h"
#include "Temperature.h"

#define LOCTEXT_NAMESPACE "NightFrost"


namespace NightFrostPrivate
{
	// Apart from the weather's and the temperature's rolls.
	constexpr uint32 FrostSalt = 0xF205u;
}


int32 NightFrost::GetDayTemperature(int32 InSeed, int32 InDay, EWeatherType InWeather)
{
	return Temperature::GetTemperature(FarmCalendar::GetSeason(InDay), InWeather, 0, Temperature::GetDayVariation(InSeed, InDay));
}

int32 NightFrost::GetNightTemperature(int32 InSeed, int32 InDay, EWeatherType InWeather)
{
	const int32 Day = GetDayTemperature(InSeed, InDay, InWeather);
	const auto Chance = FrostRisk::Chance(Day, InWeather == EWeatherType::Clear);
	// A day already at frost has no mild night. Above that the roll decides.
	const auto bFrost = Day <= 0 || WeatherRules::Roll01(InSeed, InDay, NightFrostPrivate::FrostSalt) < Chance;
	return bFrost ? FMath::Min(Day, 0) : Day;
}

TArray<FText> NightFrost::GetNews(int32 InKilled, int32 InTender, bool bInFrostTonight, int32 InDay)
{
	TArray<FText> Lines;
	if (InKilled > 0) Lines.Add(FText::Format(LOCTEXT("Killed", "Frost killed {0} {0}|plural(one=crop,other=crops)"), InKilled));
	if (InTender <= 0) return Lines;

	const int32 DaysToWinter = SeasonEnd::DaysLeft(InDay) + 1;
	if (bInFrostTonight)
	{
		Lines.Add(FText::Format(LOCTEXT("Tonight", "Frost tonight will kill {0} {0}|plural(one=crop,other=crops)"), InTender));
	}
	else if (FarmCalendar::GetSeason(InDay) == EFarmSeason::Autumn && DaysToWinter <= WarningDays)
	{
		Lines.Add(FText::Format(LOCTEXT("WinterSoon", "Winter in {0} {0}|plural(one=day,other=days): its frost will kill {1} {1}|plural(one=crop,other=crops)"),
			DaysToWinter, InTender));
	}
	return Lines;
}

#undef LOCTEXT_NAMESPACE
