// How much water a rain barrel collects and gives.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "RainBarrel.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FRainBarrelSpec, "ChillFarmGame.Farming.RainBarrel", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FRainBarrelSpec)

void FRainBarrelSpec::Define()
{
	Describe("Collect", [this]()
	{
		It("adds 40 on Rain and 80 on Storm", [this]()
		{
			TestEq(*this, TEXT("Rain"), RainBarrel::Collect(0, EWeatherType::Rain), 40);
			TestEq(*this, TEXT("Storm"), RainBarrel::Collect(0, EWeatherType::Storm), 80);
		});

		It("adds nothing on other weather", [this]()
		{
			TestEq(*this, TEXT("Clear"), RainBarrel::Collect(50, EWeatherType::Clear), 50);
			TestEq(*this, TEXT("Snow"), RainBarrel::Collect(50, EWeatherType::Snow), 50);
			TestEq(*this, TEXT("Cloudy"), RainBarrel::Collect(50, EWeatherType::Cloudy), 50);
		});

		It("never goes above Capacity", [this]()
		{
			TestEq(*this, TEXT("Rain fills to Capacity"), RainBarrel::Collect(180, EWeatherType::Rain), RainBarrel::Capacity);
			TestEq(*this, TEXT("Storm fills to Capacity"), RainBarrel::Collect(180, EWeatherType::Storm), RainBarrel::Capacity);
			TestEq(*this, TEXT("Capacity is the cap"), RainBarrel::Capacity, 200);
		});
	});

	Describe("Draw", [this]()
	{
		It("takes what is asked when there is enough", [this]()
		{
			auto Level = 100;
			TestEq(*this, TEXT("Taken"), RainBarrel::Draw(Level, 30), 30);
			TestEq(*this, TEXT("Left"), Level, 70);
		});

		It("takes only what is left when the ask is too big", [this]()
		{
			auto Level = 20;
			TestEq(*this, TEXT("Taken"), RainBarrel::Draw(Level, 50), 20);
			TestEq(*this, TEXT("Left"), Level, 0);
		});

		It("takes nothing on a negative ask and leaves the level alone", [this]()
		{
			auto Level = 20;
			TestEq(*this, TEXT("Taken"), RainBarrel::Draw(Level, -5), 0);
			TestEq(*this, TEXT("Left"), Level, 20);
		});
	});
}

#endif
