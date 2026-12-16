// Campfire fuel: wood becomes burn time, burning drains it, the fire is lit while fuel remains.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Campfire.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FCampfireSpec, "ChillFarmGame.Farming.Campfire", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FCampfireSpec)

void FCampfireSpec::Define()
{
	// One fire, walked through the required numbers in order: wood piles up, burning drains it.
	It("takes wood, caps fuel, and burns down", [this]()
	{
		FCampfire Fire;
		TestFalse(TEXT("New fire"), Fire.IsLit());
		TestEq(*this, TEXT("AddWood(2)"), Fire.AddWood(2), 2);
		TestEq(*this, TEXT("Fuel"), Fire.Fuel, 60);
		TestTrue(TEXT("Lit"), Fire.IsLit());

		TestEq(*this, TEXT("AddWood(10)"), Fire.AddWood(10), 6);
		TestEq(*this, TEXT("Fuel at cap"), Fire.Fuel, 240);
		TestEq(*this, TEXT("AddWood(1) at cap"), Fire.AddWood(1), 0);
		TestEq(*this, TEXT("Fuel still at cap"), Fire.Fuel, 240);
		TestEq(*this, TEXT("AddWood(-1)"), Fire.AddWood(-1), 0);
		TestEq(*this, TEXT("Fuel unchanged"), Fire.Fuel, 240);

		Fire.Tick(100);
		TestEq(*this, TEXT("Fuel after Tick(100)"), Fire.Fuel, 140);
		Fire.Tick(-5);
		TestEq(*this, TEXT("Fuel after Tick(-5)"), Fire.Fuel, 140);
		TestTrue(TEXT("Still lit"), Fire.IsLit());
		Fire.Tick(500);
		TestEq(*this, TEXT("Fuel after Tick(500)"), Fire.Fuel, 0);
		TestFalse(TEXT("Not lit"), Fire.IsLit());
	});

	It("ignores zero wood and zero minutes", [this]()
	{
		FCampfire Fire;
		TestEq(*this, TEXT("AddWood(0)"), Fire.AddWood(0), 0);
		TestEq(*this, TEXT("Fuel"), Fire.Fuel, 0);
		TestFalse(TEXT("Still not lit"), Fire.IsLit());
		TestEq(*this, TEXT("AddWood(2)"), Fire.AddWood(2), 2);
		Fire.Tick(0);
		TestEq(*this, TEXT("Fuel after Tick(0)"), Fire.Fuel, 60);
		TestTrue(TEXT("Lit"), Fire.IsLit());
	});
}

#endif
