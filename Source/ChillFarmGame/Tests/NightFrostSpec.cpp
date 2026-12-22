// Frost and snow in the game: which nights freeze, what they kill, what the player is told, the seasons'
// weather, and how snow slows the farmer.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "CropSubsystem.h"
#include "CropType.h"
#include "DayCycleSubsystem.h"
#include "FarmCalendar.h"
#include "FarmerTestWorld.h"
#include "FarmStation.h"
#include "NightFrost.h"
#include "TileWorldSubsystem.h"
#include "WeatherSubsystem.h"

#include "HAL/IConsoleManager.h"
#include "Misc/ScopeExit.h"

using namespace TileTestUtils;

namespace NightFrostSpecPrivate
{
	constexpr int32 FirstWinterDay = 3 * FarmCalendar::DaysPerSeason + 1;

	const UCropType& MakeSeasonalCrop(const TArray<EFarmSeason>& InSeasons)
	{
		auto* Type = NewObject<UCropType>();
		Type->Seasons = InSeasons;
		return *Type;
	}
}


BEGIN_DEFINE_SPEC(FNightFrostSpec, "ChillFarmGame.Weather.Frost", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FNightFrostSpec)

void FNightFrostSpec::Define()
{
	using namespace NightFrostSpecPrivate;

	It("freezes winter nights only, many of them but not all", [this]()
	{
		int32 Winter = 0, Frosts = 0;
		for (int32 Seed = 1; Seed <= 20; ++Seed)
		{
			for (int32 Day = 1; Day <= FarmCalendar::DaysPerYear; ++Day)
			{
				const auto Season = FarmCalendar::GetSeason(Day);
				const auto Weather = WeatherRules::GetWeatherForDay(Seed, Day, WeatherRules::GetSeasonWeights(Season));
				const int32 Night = NightFrost::GetNightTemperature(Seed, Day, Weather.Type);
				if (Night > NightFrost::GetDayTemperature(Seed, Day, Weather.Type))
				{
					AddError(FString::Printf(TEXT("Seed %d: night %d is warmer than its day"), Seed, Day));
					return;
				}
				const auto bFrost = Night <= 0;
				if (Season == EFarmSeason::Winter)
				{
					++Winter;
					Frosts += bFrost ? 1 : 0;
				}
				else if (bFrost)
				{
					AddError(FString::Printf(TEXT("Seed %d: frost on day %d"), Seed, Day));
					return;
				}
			}
		}
		TestTrue(FString::Printf(TEXT("%d of %d winter nights"), Frosts, Winter), Frosts > Winter / 4 && Frosts < Winter);
	});

	It("kills the crops that do not grow in winter and leaves their field", [this]()
	{
		auto* Tiles = NewObject<UTileWorldSubsystem>();
		Tiles->SetGrid(MakeGrid({ TEXT("FFF") }));
		auto* Crops = NewObject<UCropSubsystem>();
		Crops->BindToTileWorld(*Tiles);
		Crops->Plant(FIntPoint(0, 0), MakeSeasonalCrop({ EFarmSeason::Autumn }));
		Crops->Plant(FIntPoint(1, 0), MakeSeasonalCrop({ EFarmSeason::Autumn, EFarmSeason::Winter }));
		Crops->Plant(FIntPoint(2, 0), MakeSeasonalCrop({}));

		int32 Broadcasts = 0;
		Crops->OnCropsChanged.AddLambda([&Broadcasts](TConstArrayView<FIntPoint>) { ++Broadcasts; });
		TestEq(*this, TEXT("One degree is no frost"), Crops->Freeze(1), 0);
		TestEq(*this, TEXT("Nothing to redraw"), Broadcasts, 0);

		TestEq(*this, TEXT("Frost"), Crops->Freeze(0), 1);
		TestFalse(TEXT("The autumn crop is gone"), Crops->HasCrop(FIntPoint(0, 0)));
		TestTrue(TEXT("The winter crop stands"), Crops->HasCrop(FIntPoint(1, 0)));
		TestTrue(TEXT("The all-year crop stands"), Crops->HasCrop(FIntPoint(2, 0)));
		TestTrue(TEXT("Still a field"), Tiles->GetGrid().GetTile(FIntPoint(0, 0)).Type == ETileType::Farmland);
		TestEq(*this, TEXT("Redrawn once"), Broadcasts, 1);
	});

	It("kills on the night the bed warned of, and not before", [this]()
	{
		// The new morning would save over the player's slot.
		auto* Autosave = IConsoleManager::Get().FindConsoleVariable(TEXT("CFG.Save.Autosave"));
		if (!TestNotNull(TEXT("The autosave switch"), Autosave)) return;
		const auto SavedAutosave = Autosave->GetBool();
		Autosave->Set(false, ECVF_SetByCode);
		ON_SCOPE_EXIT { Autosave->Set(SavedAutosave, ECVF_SetByCode); };

		FFarmerTestWorld Test;
		auto* Crops = Test.World->GetSubsystem<UCropSubsystem>();
		auto* Days = Test.World->GetSubsystem<UDayCycleSubsystem>();
		auto* Weather = Test.World->GetSubsystem<UWeatherSubsystem>();
		Test.World->GetSubsystem<UTileWorldSubsystem>()->SetGrid(MakeGrid({ TEXT("F") }));
		Weather->SetSeed(1);
		Crops->Plant(FIntPoint(0, 0), MakeSeasonalCrop({ EFarmSeason::Autumn }));

		auto DoesBedWarn = [Days, Weather]()
		{
			FStationContext Context;
			Context.DayCycle = Days;
			Context.Weather = Weather;
			return FarmStations::Describe(EFarmStationKind::Bed, Context).Lines.ContainsByPredicate([](const FText& InLine)
			{
				return InLine.ToString() == TEXT("Frost tonight");
			});
		};

		Days->RestoreTime(FirstWinterDay - 1, 0.f);
		for (int32 Night = 0; Night < FarmCalendar::DaysPerSeason; ++Night)
		{
			const auto bWarned = DoesBedWarn();
			Days->StartNextDay();
			TestEq(*this, TEXT("Killed"), Days->GetFrostKills(), bWarned ? 1 : 0);
			TestTrue(TEXT("The crop follows"), Crops->HasCrop(FIntPoint(0, 0)) != bWarned);
			if (bWarned) return;
		}
		AddError(TEXT("No frost all winter"));
	});

	It("tells the player before and after", [this]()
	{
		auto Get = [](int32 InKilled, int32 InTender, bool bInFrost, int32 InDay)
		{
			TArray<FString> Lines;
			for (const auto& Line : NightFrost::GetNews(InKilled, InTender, bInFrost, InDay)) Lines.Add(Line.ToString());
			return FString::Join(Lines, TEXT("|"));
		};
		TestEqual(TEXT("Nothing planted"), Get(0, 0, true, FirstWinterDay), FString());
		TestEqual(TEXT("Tonight"), Get(0, 1, true, FirstWinterDay), FString(TEXT("Frost tonight will kill 1 crop")));
		TestEqual(TEXT("After"), Get(3, 0, true, FirstWinterDay + 1), FString(TEXT("Frost killed 3 crops")));
		TestEqual(TEXT("A mild winter night"), Get(0, 2, false, FirstWinterDay), FString());
		TestEqual(TEXT("Too early to warn"), Get(0, 2, false, FirstWinterDay - 4), FString());
		TestEqual(TEXT("Three days before"), Get(0, 2, false, FirstWinterDay - 3), FString(TEXT("Winter in 3 days: its frost will kill 2 crops")));
		TestEqual(TEXT("The day before"), Get(0, 2, false, FirstWinterDay - 1), FString(TEXT("Winter in 1 day: its frost will kill 2 crops")));
		TestEqual(TEXT("Not before summer"), Get(0, 2, false, FarmCalendar::DaysPerSeason), FString());
	});

	It("snows in winter and only then", [this]()
	{
		auto* Tiles = NewObject<UTileWorldSubsystem>();
		auto* Days = NewObject<UDayCycleSubsystem>();
		auto* Weather = NewObject<UWeatherSubsystem>();
		Weather->Bind(*Tiles, *Days);
		Weather->SetSeed(1);

		int32 WinterSnow = 0;
		for (int32 Day = 1; Day <= 4 * FarmCalendar::DaysPerYear; ++Day)
		{
			Days->RestoreTime(Day, 0.f);
			const auto bSnow = Weather->GetToday().Type == EWeatherType::Snow;
			if (FarmCalendar::GetSeason(Day) == EFarmSeason::Winter) WinterSnow += bSnow ? 1 : 0;
			else if (bSnow) AddError(FString::Printf(TEXT("Snow on day %d"), Day));
		}
		TestTrue(FString::Printf(TEXT("Snow days in four winters: %d"), WinterSnow), WinterSnow > 5);
	});

	It("lies deeper as a snow day goes on", [this]()
	{
		auto* Tiles = NewObject<UTileWorldSubsystem>();
		auto* Days = NewObject<UDayCycleSubsystem>();
		auto* Weather = NewObject<UWeatherSubsystem>();
		Weather->Bind(*Tiles, *Days);
		Weather->SetSeed(1);
		Weather->Weights = FWeatherWeights{ 0.f, 0.f, 0.f, 0.f, 1.f };

		// The day has 20 hours and the snow is full after 4.
		auto CoverAt = [Days, Weather](float InHours, int32 InDay = 1)
		{
			Days->RestoreTime(InDay, InHours / 20.f * UDayCycleSubsystem::GetDayLengthSeconds());
			return Weather->GetSnowCover();
		};
		TestNearlyEqual(TEXT("Dawn"), CoverAt(0.f), 0.f, 0.01f);
		TestNearlyEqual(TEXT("Two hours"), CoverAt(2.f), 0.5f, 0.01f);
		TestNearlyEqual(TEXT("Noon"), CoverAt(6.f), 1.f, 0.01f);
		TestNearlyEqual(TEXT("The next snow day begins with it"), CoverAt(0.f, 2), 1.f, 0.01f);
	});

	It("slows the farmer in snow, but not on a road", [this]()
	{
		FFarmerTestWorld Test;
		auto GetSpeed = [&Test]() { return Test.AbilitySystem->GetNumericAttribute(UFarmerAttributeSet::GetMoveSpeedMultiplierAttribute()); };
		const auto Before = GetSpeed();
		Test.Farmer->SetInSnow(1.f, false);
		TestNearlyEqual(TEXT("Deep snow"), GetSpeed(), 0.85f * Before, 0.001f);
		Test.Farmer->SetInSnow(0.3f, false);
		TestNearlyEqual(TEXT("Half as deep"), GetSpeed(), 0.93f * Before, 0.006f);
		Test.Farmer->SetInSnow(1.f, true);
		TestNearlyEqual(TEXT("Road"), GetSpeed(), Before, 0.001f);
		Test.Farmer->SetInSnow(1.f, false);
		Test.Farmer->SetInSnow(0.f, false);
		TestNearlyEqual(TEXT("Melted"), GetSpeed(), Before, 0.001f);
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
