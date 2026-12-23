// Specs for the weather: the pure rules (a day's weather from seed and day, the weights, the rain's
// start and the transition) and the subsystem watering farmland once the rain begins. No world: the
// subsystems are created on their own and bound to each other by hand.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "DayCycleSubsystem.h"
#include "FarmStation.h"
#include "SkyLookData.h"
#include "TileFarming.h"
#include "TileWorldSubsystem.h"
#include "WeatherRules.h"
#include "WeatherSubsystem.h"

using namespace TileTestUtils;

namespace WeatherSpecPrivate
{
	constexpr int32 Seed = 1234;

	// The first day from InFrom on with this weather.
	int32 FindDay(EWeatherType InType, int32 InFrom = 1)
	{
		const FWeatherWeights Weights;
		for (int32 Day = InFrom; Day < InFrom + 1000; ++Day)
		{
			if (WeatherRules::GetWeatherForDay(Seed, Day, Weights).Type == InType) return Day;
		}
		return INDEX_NONE;
	}

	// The first rainy day whose rain does not start at dawn, so there is a dry morning to test.
	int32 FindLateRainDay()
	{
		const FWeatherWeights Weights;
		for (int32 Day = 1; Day < 1000; ++Day)
		{
			const FDayWeather Weather = WeatherRules::GetWeatherForDay(Seed, Day, Weights);
			if (Weather.Type == EWeatherType::Rain && Weather.RainStart01 > 0.f) return Day;
		}
		return INDEX_NONE;
	}

	float Saturation(const FLinearColor& InColor)
	{
		const float Max = FMath::Max3(InColor.R, InColor.G, InColor.B);
		return Max > 0.f ? (Max - FMath::Min3(InColor.R, InColor.G, InColor.B)) / Max : 0.f;
	}

	float DayLengthSeconds()
	{
		return IConsoleManager::Get().FindConsoleVariable(TEXT("CFG.Farming.DayLengthSeconds"))->GetFloat();
	}

	// A tile world, its day cycle and its weather, wired the way a real world wires them.
	struct FFarm
	{
		UTileWorldSubsystem* Tiles = nullptr;
		UDayCycleSubsystem* Days = nullptr;
		UWeatherSubsystem* Weather = nullptr;

		explicit FFarm(std::initializer_list<const TCHAR*> InRows)
		{
			Tiles = NewObject<UTileWorldSubsystem>();
			Tiles->SetGrid(MakeGrid(InRows));
			Days = NewObject<UDayCycleSubsystem>();
			Weather = NewObject<UWeatherSubsystem>();
			Weather->Bind(*Tiles, *Days);
			Weather->SetSeed(Seed);
			// The same odds all year, as FindDay searches with.
			Weather->Weights = FWeatherWeights();
		}

		void SetTime(int32 InDay, float InTimeOfDay01) const
		{
			Days->RestoreTime(InDay, InTimeOfDay01 * DayLengthSeconds());
		}

		void Till(const FIntPoint& InTile) const
		{
			FTileChangeContext Context;
			Context.Source = ETileMutationSource::Gameplay;
			Tiles->MutateTile(InTile, TileFarming::MakeTill(), Context);
		}

		int32 WaterAt(const FIntPoint& InTile) const
		{
			return Tiles->GetGrid().GetTile(InTile).Water;
		}
	};
}

BEGIN_DEFINE_SPEC(FWeatherSpec, "ChillFarmGame.Weather", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FWeatherSpec)

void FWeatherSpec::Define()
{
	// Inside Define, not at file scope: in a unity build other specs' private names would clash.
	using namespace WeatherSpecPrivate;

	Describe("Rules", [this]()
	{
		It("gives the same weather for the same seed and day", [this]()
		{
			const FWeatherWeights Weights;
			for (int32 Day = 1; Day <= 50; ++Day)
			{
				const auto A = WeatherRules::GetWeatherForDay(Seed, Day, Weights);
				const auto B = WeatherRules::GetWeatherForDay(Seed, Day, Weights);
				if (!TestTrue(FString::Printf(TEXT("day %d repeats"), Day), A.Type == B.Type && A.RainStart01 == B.RainStart01 && A.WindYaw == B.WindYaw && A.WindStrength == B.WindStrength)) break;
			}

			int32 Differences = 0;
			for (int32 Day = 1; Day <= 50; ++Day)
			{
				Differences += WeatherRules::GetWeatherForDay(Seed, Day, Weights).Type != WeatherRules::GetWeatherForDay(Seed + 1, Day, Weights).Type ? 1 : 0;
			}
			TestTrue(TEXT("another seed has other weather"), Differences > 10);
		});

		It("gives each day a wind strength in range, mostly towards the calm end", [this]()
		{
			const FWeatherWeights Weights;
			constexpr int32 NumDays = 2000;
			int32 Calm = 0;
			float Min = 10.f, Max = 0.f;
			for (int32 Day = 1; Day <= NumDays; ++Day)
			{
				const float Strength = WeatherRules::GetWeatherForDay(Seed, Day, Weights).WindStrength;
				Min = FMath::Min(Min, Strength);
				Max = FMath::Max(Max, Strength);
				Calm += Strength < 0.8f ? 1 : 0;
			}
			TestTrue(FString::Printf(TEXT("in range (%.3f..%.3f)"), Min, Max), Min >= WeatherRules::MinDayWindStrength && Max <= WeatherRules::MaxDayWindStrength);
			TestTrue(FString::Printf(TEXT("spans the range (%.3f..%.3f)"), Min, Max), Min < 0.52f && Max > 1.05f);
			TestTrue(FString::Printf(TEXT("most days calm (%d of %d below 0.8)"), Calm, NumDays), Calm > NumDays * 6 / 10);
		});

		It("follows the weights over many days", [this]()
		{
			const FWeatherWeights Weights;
			constexpr int32 NumDays = 8000;
			int32 Counts[4] = {0, 0, 0, 0};
			for (int32 Day = 1; Day <= NumDays; ++Day)
			{
				++Counts[static_cast<int32>(WeatherRules::GetWeatherForDay(Seed, Day, Weights).Type)];
			}
			TestNearlyEqual(TEXT("clear"), Counts[0] / float(NumDays), 0.50f, 0.025f);
			TestNearlyEqual(TEXT("cloudy"), Counts[1] / float(NumDays), 0.25f, 0.025f);
			TestNearlyEqual(TEXT("rain"), Counts[2] / float(NumDays), 0.20f, 0.025f);
			TestNearlyEqual(TEXT("storm"), Counts[3] / float(NumDays), 0.05f, 0.015f);
		});

		It("picks by weight and never a weather with none", [this]()
		{
			FWeatherWeights Weights;
			Weights.Clear = 0.f;
			Weights.Cloudy = 1.f;
			Weights.Rain = 0.f;
			Weights.Storm = 1.f;
			TestTrue(TEXT("low roll"), WeatherRules::Pick(Weights, 0.f) == EWeatherType::Cloudy);
			TestTrue(TEXT("high roll"), WeatherRules::Pick(Weights, 0.99f) == EWeatherType::Storm);
			TestTrue(TEXT("roll of 1"), WeatherRules::Pick(Weights, 1.f) == EWeatherType::Storm);
			FWeatherWeights None;
			None.Clear = None.Cloudy = None.Rain = None.Storm = 0.f;
			TestTrue(TEXT("no weights is clear"), WeatherRules::Pick(None, 0.5f) == EWeatherType::Clear);
		});

		It("starts the rain at dawn or during the day, cloudy until then", [this]()
		{
			const FWeatherWeights Weights;
			for (int32 Day = 1; Day <= 400; ++Day)
			{
				const FDayWeather Weather = WeatherRules::GetWeatherForDay(Seed, Day, Weights);
				if (!WeatherRules::IsWet(Weather.Type))
				{
					if (!TestEqual(TEXT("dry days have no rain start"), Weather.RainStart01, 0.f)) break;
					continue;
				}
				const bool bValid = Weather.RainStart01 == 0.f
					|| (Weather.RainStart01 >= WeatherRules::EarliestRainStart01 && Weather.RainStart01 <= WeatherRules::LatestRainStart01);
				if (!TestTrue(FString::Printf(TEXT("day %d rain start %.2f"), Day, Weather.RainStart01), bValid)) break;
			}

			FDayWeather Rain;
			Rain.Type = EWeatherType::Rain;
			Rain.RainStart01 = 0.4f;
			const auto Before = WeatherRules::GetWeatherAt(Rain, 0.3f);
			TestTrue(TEXT("dry before"), !Before.bRaining && Before.From == EWeatherType::Cloudy && Before.Blend == 0.f);
			const auto Starting = WeatherRules::GetWeatherAt(Rain, 0.4f + 0.5f * WeatherRules::TransitionDays);
			TestTrue(TEXT("raining once begun"), Starting.bRaining && Starting.To == EWeatherType::Rain);
			TestNearlyEqual(TEXT("halfway through the transition"), Starting.Blend, 0.5f, 0.01f);
			TestNearlyEqual(TEXT("turned after the transition"), WeatherRules::GetWeatherAt(Rain, 0.9f).Blend, 1.f, 0.001f);

			FDayWeather Clear;
			const auto ClearNow = WeatherRules::GetWeatherAt(Clear, 0.5f);
			TestTrue(TEXT("clear day stays clear"), !ClearNow.bRaining && ClearNow.To == EWeatherType::Clear && ClearNow.Blend == 1.f);
		});

		It("makes a good share of clear days sunny, without a cloud", [this]()
		{
			const FWeatherWeights Weights;
			const USkyLookData& Look = *GetDefault<USkyLookData>();
			constexpr int32 NumDays = 8000;
			int32 Clear = 0, Sunny = 0;
			bool bCoverMatches = true, bOthersUntouched = true;
			for (int32 Day = 1; Day <= NumDays; ++Day)
			{
				const auto Weather = WeatherRules::GetWeatherForDay(Seed, Day, Weights);
				if (Weather.Type != EWeatherType::Clear)
				{
					bOthersUntouched &= Weather.Cloudiness == 1.f;
					continue;
				}
				++Clear;
				const bool bSunny = WeatherRules::IsSunny(Weather.Type, Weather.Cloudiness);
				Sunny += bSunny ? 1 : 0;
				const float Cover = Look.GetWeatherLook(WeatherRules::GetWeatherAt(Weather, 0.5f)).CloudCover;
				bCoverMatches &= bSunny ? Cover == 0.f : Cover > 0.05f;
			}
			TestNearlyEqual(TEXT("share of clear days"), Sunny / float(Clear), WeatherRules::SunnyShare, 0.025f);
			TestTrue(TEXT("sunny days have no clouds, other clear days have some"), bCoverMatches);
			TestTrue(TEXT("other weather keeps its clouds"), bOthersUntouched);
		});

		It("blends the sky's look from the weather before to the weather now", [this]()
		{
			const USkyLookData& Look = *GetDefault<USkyLookData>();
			FWeatherNow Now;
			Now.From = EWeatherType::Cloudy;
			Now.To = EWeatherType::Storm;
			Now.Blend = 0.5f;
			const float Expected = 0.5f * (Look.GetWeatherLook(EWeatherType::Cloudy).CloudCover + Look.GetWeatherLook(EWeatherType::Storm).CloudCover);
			TestNearlyEqual(TEXT("halfway cover"), Look.GetWeatherLook(Now).CloudCover, Expected, 0.001f);
			TestTrue(TEXT("storms are cloudier than clear days"), Look.GetWeatherLook(EWeatherType::Storm).CloudCover > Look.GetWeatherLook(EWeatherType::Clear).CloudCover);
			TestTrue(TEXT("storms are windier"), Look.GetWeatherLook(EWeatherType::Storm).WindSpeed > Look.GetWeatherLook(EWeatherType::Rain).WindSpeed);
		});
	});

	Describe("Looks", [this]()
	{
		It("soaks the ground once the rain begins and dries it the morning after", [this]()
		{
			FDayWeather Dry;
			FDayWeather Rain;
			Rain.Type = EWeatherType::Rain;
			Rain.RainStart01 = 0.3f;

			TestEqual(TEXT("dry days stay dry"), WeatherRules::GetWetness(Dry, Dry, 0.5f), 0.f);
			TestEqual(TEXT("dry before the rain"), WeatherRules::GetWetness(Dry, Rain, 0.2f), 0.f);
			TestNearlyEqual(TEXT("half soaked"), WeatherRules::GetWetness(Dry, Rain, 0.3f + 0.5f * WeatherRules::WetRampDays), 0.5f, 0.01f);
			TestEqual(TEXT("soaked"), WeatherRules::GetWetness(Dry, Rain, 0.9f), 1.f);
			TestEqual(TEXT("wet at dawn after rain"), WeatherRules::GetWetness(Rain, Dry, 0.f), 1.f);
			TestNearlyEqual(TEXT("drying"), WeatherRules::GetWetness(Rain, Dry, 0.5f * WeatherRules::DryDays), 0.5f, 0.01f);
			TestEqual(TEXT("dry by mid-morning"), WeatherRules::GetWetness(Rain, Dry, 2.f * WeatherRules::DryDays), 0.f);
		});

		It("rains on screen only once the rain has begun", [this]()
		{
			const USkyLookData& Look = *GetDefault<USkyLookData>();
			FDayWeather Storm;
			Storm.Type = EWeatherType::Storm;
			Storm.RainStart01 = 0.5f;
			TestEqual(TEXT("no rain in the cloudy morning"), Look.GetWeatherLook(WeatherRules::GetWeatherAt(Storm, 0.4f)).RainAmount, 0.f);
			TestTrue(TEXT("full rain later"), Look.GetWeatherLook(WeatherRules::GetWeatherAt(Storm, 0.9f)).RainAmount > 0.9f);
			TestTrue(TEXT("lightning only in storms"), Look.GetWeatherLook(EWeatherType::Storm).LightningPerMinute > 0.f && Look.GetWeatherLook(EWeatherType::Rain).LightningPerMinute == 0.f);
		});

		It("makes rainy light dimmer, flatter and greyer, and the fog denser", [this]()
		{
			const USkyLookData& Look = *GetDefault<USkyLookData>();
			const auto Clear = Look.SampleCurves(12.f);
			FSkyLookSample Rainy = Clear;
			USkyLookData::ApplyWeather(Rainy, Look.GetWeatherLook(EWeatherType::Rain));

			TestTrue(TEXT("dimmer sun"), Rainy.SunIntensity < 0.6f * Clear.SunIntensity);
			TestTrue(TEXT("greyer sky"), Saturation(Rainy.ZenithColor) < Saturation(Clear.ZenithColor));
			TestTrue(TEXT("flatter light"), Rainy.LitTint.GetLuminance() - Rainy.ShadowTint.GetLuminance() < Clear.LitTint.GetLuminance() - Clear.ShadowTint.GetLuminance());
			TestTrue(TEXT("denser fog"), Rainy.FogDensity > Clear.FogDensity);

			FSkyLookSample Unchanged = Clear;
			USkyLookData::ApplyWeather(Unchanged, Look.GetWeatherLook(EWeatherType::Clear));
			TestNearlyEqual(TEXT("clear keeps the sun"), Unchanged.SunIntensity, Clear.SunIntensity, 0.001f);
		});
	});

	Describe("Showing", [this]()
	{
		It("names a day's weather and when its rain comes", [this]()
		{
			FDayWeather Clear;
			TestEqual(TEXT("clear"), WeatherRules::DescribeDay(Clear).ToString(), FString(TEXT("Clear")));

			FDayWeather Sunny;
			Sunny.Cloudiness = 0.f;
			TestEqual(TEXT("sunny"), WeatherRules::DescribeDay(Sunny).ToString(), FString(TEXT("Sunny")));
			TestEqual(TEXT("sunny now"), WeatherRules::DescribeNow(WeatherRules::GetWeatherAt(Sunny, 0.5f)).ToString(), FString(TEXT("Sunny")));

			FDayWeather Storm;
			Storm.Type = EWeatherType::Storm;
			TestEqual(TEXT("storm from dawn"), WeatherRules::DescribeDay(Storm).ToString(), FString(TEXT("Storm all day")));

			FDayWeather Rain;
			Rain.Type = EWeatherType::Rain;
			Rain.RainStart01 = 0.425f;  // 6:00 + 0.425 * 20 hours = 14:30
			TestEqual(TEXT("rain later"), WeatherRules::DescribeDay(Rain).ToString(), FString(TEXT("Rain from 14:30")));

			FWeatherNow Turning;
			Turning.From = EWeatherType::Cloudy;
			Turning.To = EWeatherType::Rain;
			Turning.Blend = 0.2f;
			TestEqual(TEXT("still cloudy"), WeatherRules::DescribeNow(Turning).ToString(), FString(TEXT("Cloudy")));
			Turning.Blend = 0.8f;
			TestEqual(TEXT("raining"), WeatherRules::DescribeNow(Turning).ToString(), FString(TEXT("Rain")));
		});

		It("shows tomorrow's forecast on the bed", [this]()
		{
			const auto Farm = FFarm({TEXT("G")});
			Farm.SetTime(3, 0.5f);
			FStationContext Context;
			Context.DayCycle = Farm.Days;
			Context.Weather = Farm.Weather;

			const FString Expected = FString::Printf(TEXT("Tomorrow: %s"), *WeatherRules::DescribeDay(Farm.Weather->GetTomorrow()).ToString());
			const auto Bed = FarmStations::Describe(EFarmStationKind::Bed, Context);
			TestTrue(TEXT("forecast line"), Bed.Lines.ContainsByPredicate([&Expected](const FText& InLine) { return InLine.ToString() == Expected; }));

			Context.Weather = nullptr;
			const FTileDescription NoWeather = FarmStations::Describe(EFarmStationKind::Bed, Context);
			TestFalse(TEXT("no forecast without weather"), NoWeather.Lines.ContainsByPredicate([](const FText& InLine) { return InLine.ToString().StartsWith(TEXT("Tomorrow")); }));
		});
	});

	Describe("Subsystem", [this]()
	{
		It("forecasts tomorrow as the next day's weather", [this]()
		{
			const auto Farm = FFarm({TEXT("GGG")});
			for (int32 Day = 1; Day <= 20; ++Day)
			{
				Farm.SetTime(Day, 0.5f);
				const auto Tomorrow = Farm.Weather->GetTomorrow();
				Farm.SetTime(Day + 1, 0.f);
				if (!TestTrue(FString::Printf(TEXT("forecast for day %d"), Day + 1), Farm.Weather->GetToday().Type == Tomorrow.Type)) break;
			}
		});

		It("waters farmland only, once the rain begins", [this]()
		{
			const int32 Day = FindLateRainDay();
			if (!TestTrue(TEXT("a late rain day exists"), Day != INDEX_NONE)) return;
			const float Start = WeatherRules::GetWeatherForDay(Seed, Day, FWeatherWeights()).RainStart01;

			const auto Farm = FFarm({TEXT("FFG"), TEXT("DFW")});
			Farm.SetTime(Day, Start * 0.5f);
			Farm.Weather->Update();
			TestEq(*this, TEXT("dry before the rain"), Farm.WaterAt(FIntPoint(0, 0)), 0);

			Farm.SetTime(Day, Start + 0.01f);
			Farm.Weather->Update();
			TestEq(*this, TEXT("first field"), Farm.WaterAt(FIntPoint(0, 0)), 50);
			TestEq(*this, TEXT("second field"), Farm.WaterAt(FIntPoint(1, 0)), 50);
			TestEq(*this, TEXT("third field"), Farm.WaterAt(FIntPoint(1, 1)), 50);
			TestEq(*this, TEXT("grass not watered"), Farm.WaterAt(FIntPoint(2, 0)), 0);
			TestEq(*this, TEXT("dirt not watered"), Farm.WaterAt(FIntPoint(0, 1)), 0);
			TestEq(*this, TEXT("water not watered"), Farm.WaterAt(FIntPoint(2, 1)), 0);
		});

		It("waters farmland tilled while it rains", [this]()
		{
			const int32 Day = FindDay(EWeatherType::Rain);
			if (!TestTrue(TEXT("a rain day exists"), Day != INDEX_NONE)) return;

			const auto Farm = FFarm({TEXT("FG")});
			Farm.SetTime(Day, 0.95f);
			Farm.Weather->Update();
			Farm.Till(FIntPoint(1, 0));
			TestEq(*this, TEXT("dry until the next update"), Farm.WaterAt(FIntPoint(1, 0)), 0);
			Farm.Weather->Update();
			TestEq(*this, TEXT("new field watered"), Farm.WaterAt(FIntPoint(1, 0)), 50);

			const auto Field = FIntPoint(0, 0);
			const auto& Tile = Farm.Tiles->GetGrid().GetTile(Field);
			FTileChangeContext Context;
			Context.Source = ETileMutationSource::Gameplay;
			Farm.Tiles->MutateTile(Field, TileFarming::MakeWater(Tile, 40), Context);
			Farm.Weather->Update();
			TestEq(*this, TEXT("a pour does not trigger more rain"), Farm.WaterAt(Field), 90);
		});

		It("leaves the farm dry on a clear day", [this]()
		{
			const int32 Day = FindDay(EWeatherType::Clear);
			if (!TestTrue(TEXT("a clear day exists"), Day != INDEX_NONE)) return;

			const auto Farm = FFarm({TEXT("FF")});
			Farm.SetTime(Day, 0.9f);
			Farm.Weather->Update();
			TestEq(*this, TEXT("first field dry"), Farm.WaterAt(FIntPoint(0, 0)), 0);
			TestEq(*this, TEXT("second field dry"), Farm.WaterAt(FIntPoint(1, 0)), 0);
		});

		It("gives the same weather and watering after a load mid-rain", [this]()
		{
			const int32 Day = FindDay(EWeatherType::Rain);
			if (!TestTrue(TEXT("a rain day exists"), Day != INDEX_NONE)) return;

			// A farm loaded in the middle of a rainy afternoon: a fresh weather subsystem, the day and
			// time restored, the saved field dry because it was tilled after the save.
			const auto Farm = FFarm({TEXT("F")});
			Farm.SetTime(Day, 0.95f);
			const auto Before = Farm.Weather->GetToday();
			Farm.Weather->Update();
			TestEq(*this, TEXT("watered after the load"), Farm.WaterAt(FIntPoint(0, 0)), 50);

			auto* Reloaded = NewObject<UWeatherSubsystem>();
			Reloaded->Bind(*Farm.Tiles, *Farm.Days);
			Reloaded->SetSeed(Seed);
			TestTrue(TEXT("same weather"), Reloaded->GetToday().Type == Before.Type
				&& Reloaded->GetToday().RainStart01 == Before.RainStart01);

			FTileChangeContext Context;
			Context.Source = ETileMutationSource::SaveGame;
			Farm.Tiles->MutateTile(FIntPoint(0, 0), FTileMutation().SetWater(75), Context);
			Farm.SetTime(Day, 0.95f);
			Reloaded->Update();
			TestEq(*this, TEXT("saved rain is not added twice"), Farm.WaterAt(FIntPoint(0, 0)), 75);
		});
	});
}

#endif
