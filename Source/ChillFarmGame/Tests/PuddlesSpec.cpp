// Specs for the puddles: which tiles hold rain water and how much (TilePuddles, pure grid maths), and
// how full the puddles are through a wet day and the morning after (WeatherRules::GetPuddleLevel).

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "TilePuddles.h"
#include "WeatherRules.h"

using namespace TileTestUtils;

namespace PuddlesSpecPrivate
{
	FDayWeather MakeDay(EWeatherType InType, float InRainStart01 = 0.f)
	{
		FDayWeather Day;
		Day.Type = InType;
		Day.RainStart01 = InRainStart01;
		return Day;
	}

	FString DescribeEdges(uint8 InEdges)
	{
		FString Text;
		if (InEdges & TilePuddles::NorthEdge) Text += TEXT("N");
		if (InEdges & TilePuddles::EastEdge) Text += TEXT("E");
		if (InEdges & TilePuddles::SouthEdge) Text += TEXT("S");
		if (InEdges & TilePuddles::WestEdge) Text += TEXT("W");
		return Text.IsEmpty() ? TEXT("-") : Text;
	}
}

using namespace PuddlesSpecPrivate;


BEGIN_DEFINE_SPEC(FPuddlesSpec, "ChillFarmGame.Weather.Puddles", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FPuddlesSpec)

void FPuddlesSpec::Define()
{
	Describe("TilePuddles", [this]()
	{
		It("holds no water on grass, sand, rock or water", [this]()
		{
			const FTileGrid Grid = MakeGrid({ TEXT("GSRW") });
			for (int32 X = 0; X < 4; ++X)
			{
				TestEqual(*FString::Printf(TEXT("Capacity of %c"), TEXT("GSRW")[X]), TilePuddles::GetCapacity(Grid, FIntPoint(X, 0)), 0.f);
			}
		});

		It("holds most on roads, then dirt, then farmland", [this]()
		{
			TestTrue(TEXT("Road holds more than dirt"), TilePuddles::GetTypeCapacity(ETileType::Road) > TilePuddles::GetTypeCapacity(ETileType::Dirt));
			TestTrue(TEXT("Dirt holds more than farmland"), TilePuddles::GetTypeCapacity(ETileType::Dirt) > TilePuddles::GetTypeCapacity(ETileType::Farmland));
			TestTrue(TEXT("Farmland holds some"), TilePuddles::GetTypeCapacity(ETileType::Farmland) > 0.f);
		});

		It("varies a tile's capacity a little around its type's", [this]()
		{
			const FTileGrid Grid = MakeGrid({ TEXT("DDDDDDDD"), TEXT("DDDDDDDD"), TEXT("DDDDDDDD") });
			const float Type = TilePuddles::GetTypeCapacity(ETileType::Dirt);
			float Lowest = 1.f;
			float Highest = 0.f;
			for (int32 X = 0; X < 8; ++X)
			{
				const float Capacity = TilePuddles::GetCapacity(Grid, FIntPoint(X, 1));
				Lowest = FMath::Min(Lowest, Capacity);
				Highest = FMath::Max(Highest, Capacity);
			}
			TestTrue(TEXT("No tile below the variation"), Lowest >= Type * (1.f - TilePuddles::TileVariation) - KINDA_SMALL_NUMBER);
			TestTrue(TEXT("No tile above the variation"), Highest <= Type * (1.f + TilePuddles::TileVariation) + KINDA_SMALL_NUMBER);
			TestTrue(TEXT("Not every tile the same"), Highest - Lowest > 0.01f);
		});

		It("holds more in a low spot", [this]()
		{
			const FTileGrid Flat = MakeGrid({ TEXT("GGG"), TEXT("GDG"), TEXT("GGG") });
			FTileGrid Dip = MakeGrid({ TEXT("GGG"), TEXT("GDG"), TEXT("GGG") });
			SetHeights(Dip, { TEXT("111"), TEXT("101"), TEXT("111") });
			TestTrue(TEXT("The dip holds more"), TilePuddles::GetCapacity(Dip, FIntPoint(1, 1)) > TilePuddles::GetCapacity(Flat, FIntPoint(1, 1)) + 0.1f);
		});

		It("never holds more than 1", [this]()
		{
			FTileGrid Pit = MakeGrid({ TEXT("PPP"), TEXT("PPP"), TEXT("PPP") });
			SetHeights(Pit, { TEXT("222"), TEXT("202"), TEXT("222") });
			TestTrue(TEXT("At most 1"), TilePuddles::GetCapacity(Pit, FIntPoint(1, 1)) <= 1.f);
		});

		It("holds none on a slope or off the map", [this]()
		{
			FTileGrid Grid = MakeGrid({ TEXT("DD") });
			Grid.ApplyMutation(FIntPoint(0, 0), FTileMutation().SetSlope(Corners(ETileCorner::NorthEast | ETileCorner::SouthEast)));
			TestEqual(TEXT("Slope"), TilePuddles::GetCapacity(Grid, FIntPoint(0, 0)), 0.f);
			TestTrue(TEXT("The flat tile next to it holds some"), TilePuddles::GetCapacity(Grid, FIntPoint(1, 0)) > 0.f);
			TestEqual(TEXT("Off the map"), TilePuddles::GetCapacity(Grid, FIntPoint(5, 0)), 0.f);
		});

		It("marks the sides next to dry tiles, other levels and the map edge", [this]()
		{
			FTileGrid Grid = MakeGrid({ TEXT("GDD"), TEXT("DDD"), TEXT("DDD") });
			SetHeights(Grid, { TEXT("000"), TEXT("001"), TEXT("000") });

			TestEqual(TEXT("Top middle"), DescribeEdges(TilePuddles::GetDryEdges(Grid, FIntPoint(1, 0))), FString(TEXT("NW")));
			TestEqual(TEXT("Centre, its east a level up"), DescribeEdges(TilePuddles::GetDryEdges(Grid, FIntPoint(1, 1))), FString(TEXT("E")));
			TestEqual(TEXT("Bottom middle"), DescribeEdges(TilePuddles::GetDryEdges(Grid, FIntPoint(1, 2))), FString(TEXT("S")));
			TestEqual(TEXT("Bottom left corner"), DescribeEdges(TilePuddles::GetDryEdges(Grid, FIntPoint(0, 2))), FString(TEXT("SW")));
		});

		It("puts the capacity and the dry sides in the custom data", [this]()
		{
			const FTileGrid Grid = MakeGrid({ TEXT("GD") });
			float Data[TilePuddles::NumCustomDataFloats];
			TilePuddles::MakeCustomData(Grid, FIntPoint(1, 0), Data);
			TestEqual(TEXT("Capacity"), Data[0], TilePuddles::GetCapacity(Grid, FIntPoint(1, 0)));
			TestEqual(TEXT("Dry sides"), Data[1], static_cast<float>(TilePuddles::GetDryEdges(Grid, FIntPoint(1, 0))));
		});
	});

	Describe("GetPuddleLevel", [this]()
	{
		It("stays empty through a dry day after a dry day", [this]()
		{
			for (const float Time : { 0.f, 0.3f, 0.7f, 1.f })
			{
				TestEqual(*FString::Printf(TEXT("At %.1f"), Time), WeatherRules::GetPuddleLevel(MakeDay(EWeatherType::Clear), MakeDay(EWeatherType::Cloudy), Time), 0.f);
			}
		});

		It("fills while it rains, more slowly than the ground soaks", [this]()
		{
			const FDayWeather Dry = MakeDay(EWeatherType::Clear);
			const FDayWeather Rain = MakeDay(EWeatherType::Rain, 0.2f);
			TestEqual(TEXT("Before the rain"), WeatherRules::GetPuddleLevel(Dry, Rain, 0.19f), 0.f);

			const float Soaked = 0.2f + WeatherRules::WetRampDays;
			TestEqual(TEXT("Ground soaked"), WeatherRules::GetWetness(Dry, Rain, Soaked), 1.f);
			TestTrue(TEXT("Puddles still filling"), WeatherRules::GetPuddleLevel(Dry, Rain, Soaked) < WeatherRules::RainPuddleLevel * 0.5f);

			const float Full = 0.2f + WeatherRules::PuddleFillDays;
			TestEqual(TEXT("Full"), WeatherRules::GetPuddleLevel(Dry, Rain, Full), WeatherRules::RainPuddleLevel);
			TestEqual(TEXT("Still full at the end of the day"), WeatherRules::GetPuddleLevel(Dry, Rain, 1.f), WeatherRules::RainPuddleLevel);
		});

		It("fills fuller in a storm", [this]()
		{
			const FDayWeather Dry = MakeDay(EWeatherType::Clear);
			const float Rain = WeatherRules::GetPuddleLevel(Dry, MakeDay(EWeatherType::Rain), 0.5f);
			const float Storm = WeatherRules::GetPuddleLevel(Dry, MakeDay(EWeatherType::Storm), 0.5f);
			TestTrue(TEXT("Storm fuller than rain"), Storm > Rain);
			TestTrue(TEXT("Never above 1"), Storm <= 1.f);
		});

		It("starts the morning after as full as the rain left them and dries after the ground", [this]()
		{
			const FDayWeather Yesterday = MakeDay(EWeatherType::Rain, 0.1f);
			const FDayWeather Today = MakeDay(EWeatherType::Clear);
			TestEqual(TEXT("At dawn"), WeatherRules::GetPuddleLevel(Yesterday, Today, 0.f), WeatherRules::RainPuddleLevel);

			const float GroundDry = WeatherRules::DryDays;
			TestEqual(TEXT("Ground dry"), WeatherRules::GetWetness(Yesterday, Today, GroundDry), 0.f);
			TestTrue(TEXT("Puddles still there"), WeatherRules::GetPuddleLevel(Yesterday, Today, GroundDry) > 0.f);

			TestEqual(TEXT("Gone"), WeatherRules::GetPuddleLevel(Yesterday, Today, WeatherRules::PuddleDryDays), 0.f);
		});

		It("goes on from the morning's level when it rains again, never dipping", [this]()
		{
			const FDayWeather Rain = MakeDay(EWeatherType::Rain, 0.f);
			for (const float Time : { 0.f, 0.05f, 0.1f, 0.2f, 0.5f })
			{
				TestEqual(*FString::Printf(TEXT("At %.2f"), Time), WeatherRules::GetPuddleLevel(Rain, Rain, Time), WeatherRules::RainPuddleLevel);
			}

			// Rain after a dry morning: from what the night left towards full, rising all the way.
			const FDayWeather LateRain = MakeDay(EWeatherType::Rain, 0.25f);
			float Previous = WeatherRules::GetPuddleLevel(Rain, LateRain, 0.25f);
			TestTrue(TEXT("Some left when the rain begins"), Previous > 0.f);
			for (const float Time : { 0.27f, 0.3f, 0.33f, 0.36f })
			{
				const float Level = WeatherRules::GetPuddleLevel(Rain, LateRain, Time);
				TestTrue(*FString::Printf(TEXT("Rising at %.2f"), Time), Level > Previous);
				Previous = Level;
			}
			TestEqual(TEXT("Full"), WeatherRules::GetPuddleLevel(Rain, LateRain, 0.25f + WeatherRules::PuddleFillDays), WeatherRules::RainPuddleLevel);
		});
	});
}

#endif
