// Specs for the farmer's numbers: what an action costs and clock hours as seconds. No world needed.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "FarmerRules.h"


BEGIN_DEFINE_SPEC(FFarmerRulesSpec, "ChillFarmGame.Farming.FarmerRules", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FFarmerRulesSpec)

void FFarmerRulesSpec::Define()
{
	Describe("GetEnergyCost", [this]()
	{
		It("is the base cost without effects", [this]()
		{
			TestEqual(TEXT("Till"), FarmerRules::GetEnergyCost(4.f, 1.f), 4.f);
			TestEqual(TEXT("Plant"), FarmerRules::GetEnergyCost(1.f, 1.f), 1.f);
		});

		It("rounds to a whole number, halves up", [this]()
		{
			TestEqual(TEXT("4 x 1.25"), FarmerRules::GetEnergyCost(4.f, 1.25f), 5.f);
			TestEqual(TEXT("2 x 1.25 = 2.5"), FarmerRules::GetEnergyCost(2.f, 1.25f), 3.f);
			TestEqual(TEXT("1 x 1.25"), FarmerRules::GetEnergyCost(1.f, 1.25f), 1.f);
		});

		It("costs at least 1 unless it is free", [this]()
		{
			TestEqual(TEXT("1 x 0.1"), FarmerRules::GetEnergyCost(1.f, 0.1f), 1.f);
			TestEqual(TEXT("4 x 0"), FarmerRules::GetEnergyCost(4.f, 0.f), 1.f);
			TestEqual(TEXT("Free"), FarmerRules::GetEnergyCost(0.f, 5.f), 0.f);
			TestEqual(TEXT("Negative base"), FarmerRules::GetEnergyCost(-3.f, 1.f), 0.f);
		});
	});

	Describe("Hours and seconds", [this]()
	{
		It("turns clock hours into seconds of the day", [this]()
		{
			TestEqual(TEXT("6 hours of a 600 s day"), FarmerRules::HoursToSeconds(6.f, 600.f), 180.f);
			TestEqual(TEXT("The whole day"), FarmerRules::HoursToSeconds(20.f, 600.f), 600.f);
			TestEqual(TEXT("6 hours of a 120 s day"), FarmerRules::HoursToSeconds(6.f, 120.f), 36.f);
			TestEqual(TEXT("Negative"), FarmerRules::HoursToSeconds(-1.f, 600.f), 0.f);
		});

		It("turns them back", [this]()
		{
			TestEqual(TEXT("180 s"), FarmerRules::SecondsToHours(180.f, 600.f), 6.f);
			TestEqual(TEXT("Negative"), FarmerRules::SecondsToHours(-5.f, 600.f), 0.f);
		});

		It("counts a stopped clock as the default day", [this]()
		{
			TestEqual(TEXT("6 hours"), FarmerRules::HoursToSeconds(6.f, 0.f), 180.f);
			TestEqual(TEXT("180 s"), FarmerRules::SecondsToHours(180.f, 0.f), 6.f);
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
