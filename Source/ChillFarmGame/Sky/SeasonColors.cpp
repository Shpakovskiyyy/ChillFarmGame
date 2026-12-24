#include "SeasonColors.h"

#include "SeasonBlend.h"


namespace SeasonColorsPrivate
{
	// From an sRGB colour as painted.
	FLinearColor MakeTint(const TCHAR* InHex, float InAmount)
	{
		const auto Color = FLinearColor(FColor::FromHex(InHex));
		const auto Luminance = FMath::Max(SeasonColors::GetLuminance(Color), UE_KINDA_SMALL_NUMBER);
		return FLinearColor(Color.R / Luminance, Color.G / Luminance, Color.B / Luminance, InAmount);
	}
}


float SeasonColors::GetLuminance(const FLinearColor& InColor)
{
	return 0.2126f * InColor.R + 0.7152f * InColor.G + 0.0722f * InColor.B;
}

FSeasonColors SeasonColors::Get(EFarmSeason InSeason)
{
	using namespace SeasonColorsPrivate;

	// The colours of the T-074 drawings. How much of them shows is set by eye and waits for the user's verdict.
	switch (InSeason)
	{
		case EFarmSeason::Summer: return { MakeTint(TEXT("628A22"), 0.6f), MakeTint(TEXT("38690E"), 0.6f) };
		case EFarmSeason::Autumn: return { MakeTint(TEXT("97801B"), 0.75f), MakeTint(TEXT("9F4D10"), 0.85f) };
		case EFarmSeason::Winter: return { MakeTint(TEXT("A29B6A"), 0.8f), MakeTint(TEXT("745248"), 0.85f) };
		default: return {};
	}
}

FLinearColor SeasonColors::Blend(const FLinearColor& InFrom, const FLinearColor& InTo, float InAlpha)
{
	const auto Alpha = FMath::Clamp(InAlpha, 0.f, 1.f);
	const auto FromShare = InFrom.A * (1.f - Alpha);
	const auto ToShare = InTo.A * Alpha;
	const auto Amount = FromShare + ToShare;
	if (Amount <= UE_KINDA_SMALL_NUMBER) return FLinearColor::Transparent;

	auto Color = (InFrom * FromShare + InTo * ToShare) * (1.f / Amount);
	Color.A = Amount;
	return Color;
}

FSeasonColors SeasonColors::GetForDay(int32 InDay)
{
	const auto Now = Get(FarmCalendar::GetSeason(InDay));
	const auto Next = Get(FarmCalendar::GetSeason(InDay + SeasonBlend::DaysPerSeason));
	const auto Alpha = SeasonBlend::Alpha(FarmCalendar::GetDayOfSeason(InDay));
	return { Blend(Now.Grass, Next.Grass, Alpha), Blend(Now.Leaves, Next.Leaves, Alpha) };
}
