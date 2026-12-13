// Which wildlife is out at a given hour.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "WildlifeRules.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FWildlifeRulesSpec, "ChillFarmGame.Sky.Wildlife", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FWildlifeRulesSpec)

void FWildlifeRulesSpec::Define()
{
	Describe("Butterfly", [this]()
	{
		It("is out in spring and summer daylight, only when dry", [this]()
		{
			TestTrue(TEXT("Spring morning"), WildlifeRules::IsActive(ECreature::Butterfly, EFarmSeason::Spring, 8.f, false));
			TestFalse(TEXT("Past 18"), WildlifeRules::IsActive(ECreature::Butterfly, EFarmSeason::Spring, 18.f, false));
			TestFalse(TEXT("Autumn"), WildlifeRules::IsActive(ECreature::Butterfly, EFarmSeason::Autumn, 12.f, false));
			TestFalse(TEXT("Rain"), WildlifeRules::IsActive(ECreature::Butterfly, EFarmSeason::Summer, 12.f, true));
			TestTrue(TEXT("Summer noon"), WildlifeRules::IsActive(ECreature::Butterfly, EFarmSeason::Summer, 12.f, false));
			TestFalse(TEXT("Winter"), WildlifeRules::IsActive(ECreature::Butterfly, EFarmSeason::Winter, 12.f, false));
		});
	});

	Describe("Firefly", [this]()
	{
		It("is out in summer nights, only when dry", [this]()
		{
			TestTrue(TEXT("Summer 20"), WildlifeRules::IsActive(ECreature::Firefly, EFarmSeason::Summer, 20.f, false));
			TestFalse(TEXT("Summer 19.5"), WildlifeRules::IsActive(ECreature::Firefly, EFarmSeason::Summer, 19.5f, false));
			TestFalse(TEXT("Autumn night"), WildlifeRules::IsActive(ECreature::Firefly, EFarmSeason::Autumn, 22.f, false));
			TestFalse(TEXT("Rain"), WildlifeRules::IsActive(ECreature::Firefly, EFarmSeason::Summer, 22.f, true));
		});
	});

	Describe("Bird", [this]()
	{
		It("sings from 6 to 19 outside winter, only when dry", [this]()
		{
			TestTrue(TEXT("Autumn 6"), WildlifeRules::IsActive(ECreature::Bird, EFarmSeason::Autumn, 6.f, false));
			TestFalse(TEXT("Winter"), WildlifeRules::IsActive(ECreature::Bird, EFarmSeason::Winter, 12.f, false));
			TestFalse(TEXT("Past 19"), WildlifeRules::IsActive(ECreature::Bird, EFarmSeason::Autumn, 19.f, false));
			TestFalse(TEXT("Rain"), WildlifeRules::IsActive(ECreature::Bird, EFarmSeason::Autumn, 6.f, true));
			TestTrue(TEXT("Spring 6"), WildlifeRules::IsActive(ECreature::Bird, EFarmSeason::Spring, 6.f, false));
		});
	});

	Describe("Frog", [this]()
	{
		It("calls from 19 to 26 outside winter, rain or dry", [this]()
		{
			TestTrue(TEXT("Autumn 25 in rain"), WildlifeRules::IsActive(ECreature::Frog, EFarmSeason::Autumn, 25.f, true));
			TestFalse(TEXT("Spring 18"), WildlifeRules::IsActive(ECreature::Frog, EFarmSeason::Spring, 18.f, false));
			TestFalse(TEXT("Winter"), WildlifeRules::IsActive(ECreature::Frog, EFarmSeason::Winter, 22.f, true));
			TestTrue(TEXT("Spring 19"), WildlifeRules::IsActive(ECreature::Frog, EFarmSeason::Spring, 19.f, false));
		});
	});
}

#endif
