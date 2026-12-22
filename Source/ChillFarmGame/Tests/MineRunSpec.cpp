// FMineRun unit spec: the state rules of a mine visit, which the acceptance spec checks with its
// example numbers. Here: negative and out-of-range input, save round-trips, and the clay count.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "MineRun.h"
#include "ToolWear.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FMineRunSpec, "ChillFarmGame.Resources.MineRun", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FMineRunSpec)

void FMineRunSpec::Define()
{
	It("treats a negative size like size 1 and stores carats as given", [this]()
	{
		// OreHits clamps the size, so a negative one breaks like a size 1 rock.
		FMineRun Mine;
		FToolWear Pick(100);
		const int32 Rock = Mine.AddRock(-5);
		TestEq(*this, TEXT("AddRock returns the index"), Rock, 0);
		TestFalse(TEXT("1st strike"), Mine.Strike(Rock, 1, Pick));
		TestFalse(TEXT("2nd strike"), Mine.Strike(Rock, 1, Pick));
		TestTrue(TEXT("breaks on the 3rd like a size 1 rock"), Mine.Strike(Rock, 1, Pick));

		// A gem rock stores negative carats as given; GemValue counts them as 0.
		FMineRun Gems;
		const int32 Gem = Gems.AddGemRock(1, -2, 1);
		TestEq(*this, TEXT("the index"), Gem, 0);
		FMineRunSave Save;
		Gems.Capture(Save);
		TestEq(*this, TEXT("carats stored as given"), Save.Rocks[0].Carats, -2);
	});

	It("adds each broken gem rock to the haul once", [this]()
	{
		FMineRun Mine;
		FToolWear Pick(100);
		const int32 Gem = Mine.AddGemRock(1, 2, 1);
		const int32 Other = Mine.AddGemRock(1, 1, 0);
		TestFalse(TEXT("first gem hit once"), Mine.Strike(Gem, 1, Pick));
		TestFalse(TEXT("first gem hit twice"), Mine.Strike(Gem, 1, Pick));
		TestEq(*this, TEXT("unbroken gems"), Mine.HaulValue(), 0);
		TestTrue(TEXT("the first breaks"), Mine.Strike(Gem, 1, Pick));
		TestEq(*this, TEXT("only the broken one counts"), Mine.HaulValue(), 200);
		TestFalse(TEXT("second gem hit once"), Mine.Strike(Other, 1, Pick));
		TestFalse(TEXT("second gem hit twice"), Mine.Strike(Other, 1, Pick));
		TestTrue(TEXT("the second breaks"), Mine.Strike(Other, 1, Pick));
		TestEq(*this, TEXT("both count"), Mine.HaulValue(), 250);
	});

	It("leaves a broken rock alone even with a full pick", [this]()
	{
		FMineRun Mine;
		FToolWear Pick(100);
		const int32 Rock = Mine.AddRock(1);
		TestFalse(TEXT("1st"), Mine.Strike(Rock, 1, Pick));
		TestFalse(TEXT("2nd"), Mine.Strike(Rock, 1, Pick));
		TestTrue(TEXT("3rd breaks it"), Mine.Strike(Rock, 1, Pick));
		const int32 Before = Pick.Durability;
		TestFalse(TEXT("a broken rock takes no more"), Mine.Strike(Rock, 1, Pick));
		TestEq(*this, TEXT("the pick is unchanged"), Pick.Durability, Before);
	});

	It("clamps a negative shovel level in DigClay", [this]()
	{
		FMineRun Mine;
		TestEq(*this, TEXT("a negative level digs like level 0, dry"), Mine.DigClay(-3, false), 1);
		TestEq(*this, TEXT("a negative level digs like level 0, near water"), Mine.DigClay(-3, true), 2);
		TestEq(*this, TEXT("the count"), Mine.ClayCount(), 3);
	});

	It("round-trips the state through the save struct", [this]()
	{
		FMineRun Mine;
		FToolWear Pick(100);
		Mine.AddRock(1);
		const int32 Gem = Mine.AddGemRock(1, 2, 1);
		TestFalse(TEXT("first hit"), Mine.Strike(Gem, 1, Pick));
		TestFalse(TEXT("second hit"), Mine.Strike(Gem, 1, Pick));
		TestTrue(TEXT("gem breaks"), Mine.Strike(Gem, 1, Pick));
		TestFalse(TEXT("first hit on the plain rock"), Mine.Strike(0, 1, Pick));
		Mine.DigClay(1, true);

		FMineRunSave Save;
		Mine.Capture(Save);

		FMineRun Loaded;
		Loaded.Apply(Save);
		TestEq(*this, TEXT("the haul survives"), Loaded.HaulValue(), 200);
		TestEq(*this, TEXT("the clay survives"), Loaded.ClayCount(), 4);
		FMineRunSave Restored;
		Loaded.Capture(Restored);
		if (!TestEq(*this, TEXT("the rock count survives"), Restored.Rocks.Num(), 2)) return;
		TestEq(*this, TEXT("the plain rock is unbroken"), Restored.Rocks[0].bBroken, false);
		TestEq(*this, TEXT("the gem rock is broken"), Restored.Rocks[1].bBroken, true);
		TestEq(*this, TEXT("the plain rock's hits survived"), Restored.Rocks[0].Hits, 1);

		TestFalse(TEXT("second hit on the plain rock"), Loaded.Strike(0, 1, Pick));
		TestEq(*this, TEXT("five hits so far"), Pick.Durability, 95);
		TestTrue(TEXT("third hit breaks the loaded rock"), Loaded.Strike(0, 1, Pick));
		TestEq(*this, TEXT("six hits in all"), Pick.Durability, 94);
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
