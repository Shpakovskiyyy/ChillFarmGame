// The chance mushrooms appear on a tile, per season and rain.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Mushrooms.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FMushroomsSpec, "ChillFarmGame.Resources.Mushrooms", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FMushroomsSpec)

void FMushroomsSpec::Define()
{
	Describe("GetSpawnChancePercent", [this]()
	{
		It("gives no chance in winter, even after rain", [this]()
		{
			TestEq(*this, TEXT("Winter dry"), Mushrooms::GetSpawnChancePercent(EFarmSeason::Winter, false), 0);
			TestEq(*this, TEXT("Winter wet"), Mushrooms::GetSpawnChancePercent(EFarmSeason::Winter, true), 0);
		});

		It("raises the base chance in autumn", [this]()
		{
			TestEq(*this, TEXT("Spring dry"), Mushrooms::GetSpawnChancePercent(EFarmSeason::Spring, false), 5);
			TestEq(*this, TEXT("Autumn dry"), Mushrooms::GetSpawnChancePercent(EFarmSeason::Autumn, false), 25);
			TestEq(*this, TEXT("Summer dry"), Mushrooms::GetSpawnChancePercent(EFarmSeason::Summer, false), 5);
		});

		It("raises the chance after a rainy night", [this]()
		{
			TestEq(*this, TEXT("Spring wet"), Mushrooms::GetSpawnChancePercent(EFarmSeason::Spring, true), 20);
			TestEq(*this, TEXT("Autumn wet"), Mushrooms::GetSpawnChancePercent(EFarmSeason::Autumn, true), 40);
			TestEq(*this, TEXT("Summer wet"), Mushrooms::GetSpawnChancePercent(EFarmSeason::Summer, true), 20);
		});
	});
}

#endif
