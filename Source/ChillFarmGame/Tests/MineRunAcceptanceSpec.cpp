// The examples the mine visit must hold, with exactly their numbers: how many strikes break a rock,
// what the pick wears, what a broken gem rock adds to the haul, and what a dig gives. No world is
// needed: FMineRun is a plain class over the OreHits, GemValue, ClayDig and FToolWear rules.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "MineRun.h"
#include "ToolWear.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FMineRunAcceptanceSpec, "ChillFarmGame.Resources.MineRun.Acceptance", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FMineRunAcceptanceSpec)

void FMineRunAcceptanceSpec::Define()
{
	It("breaks a size 1 rock on the 3rd strike at tier 1, and a pick at 100 ends at 97", [this]()
	{
		FMineRun Mine;
		FToolWear Pick(100);
		const int32 Rock = Mine.AddRock(1);
		TestEq(*this, TEXT("AddRock returns the index"), Rock, 0);

		TestFalse(TEXT("1st strike"), Mine.Strike(Rock, 1, Pick));
		TestFalse(TEXT("2nd strike"), Mine.Strike(Rock, 1, Pick));
		TestTrue(TEXT("breaks on the 3rd"), Mine.Strike(Rock, 1, Pick));
		TestEq(*this, TEXT("the pick wore by 3"), Pick.Durability, 97);
	});

	It("breaks size 3 tier 1 on the 9th strike, size 3 tier 3 on the 5th, size 1 tier 2 on the 1st", [this]()
	{
		{
			FMineRun Mine;
			FToolWear Pick(100);
			const int32 Rock = Mine.AddRock(3);
			for (int32 Attempt = 1; Attempt <= 8; ++Attempt)
				TestFalse(*FString::Printf(TEXT("strike %d"), Attempt), Mine.Strike(Rock, 1, Pick));
			TestTrue(TEXT("breaks on the 9th"), Mine.Strike(Rock, 1, Pick));
		}
		{
			FMineRun Mine;
			FToolWear Pick(100);
			const int32 Rock = Mine.AddRock(3);
			for (int32 Attempt = 1; Attempt <= 4; ++Attempt)
				TestFalse(*FString::Printf(TEXT("strike %d"), Attempt), Mine.Strike(Rock, 3, Pick));
			TestTrue(TEXT("breaks on the 5th"), Mine.Strike(Rock, 3, Pick));
		}
		{
			FMineRun Mine;
			FToolWear Pick(100);
			const int32 Rock = Mine.AddRock(1);
			TestTrue(TEXT("breaks on the 1st"), Mine.Strike(Rock, 2, Pick));
		}
	});

	It("breaks a size 3 rock on the 5th strike when the last one is tier 3", [this]()
	{
		FMineRun Mine;
		FToolWear Pick(100);
		const int32 Rock = Mine.AddRock(3);
		for (int32 Attempt = 1; Attempt <= 4; ++Attempt)
			TestFalse(*FString::Printf(TEXT("tier 1 strike %d"), Attempt), Mine.Strike(Rock, 1, Pick));
		TestTrue(TEXT("the tier 3 strike breaks it"), Mine.Strike(Rock, 3, Pick));
	});

	It("leaves a size 1 rock unbroken when a FToolWear(2) pick runs out", [this]()
	{
		FMineRun Mine;
		FToolWear Pick(2);
		const int32 Rock = Mine.AddRock(1);

		TestFalse(TEXT("1st strike wears the pick"), Mine.Strike(Rock, 1, Pick));
		TestFalse(TEXT("2nd strike wears the pick"), Mine.Strike(Rock, 1, Pick));
		TestTrue(TEXT("the pick is broken"), Pick.IsBroken());
		TestFalse(TEXT("the 3rd strike does nothing"), Mine.Strike(Rock, 1, Pick));
		TestEq(*this, TEXT("the broken pick wears nothing"), Pick.Durability, 0);

		// The rock stands at 2 of its 3 hits; the next strike is the third one, so it breaks.
		Pick.Repair();
		TestTrue(TEXT("the 3rd hit breaks the rock"), Mine.Strike(Rock, 1, Pick));
	});

	It("ignores a broken rock and index 99, wearing nothing", [this]()
	{
		FMineRun Mine;
		FToolWear Pick(100);
		const int32 Rock = Mine.AddRock(1);
		for (int32 Attempt = 0; Attempt < 3; ++Attempt)
			TestEq(*this, *FString::Printf(TEXT("strike %d"), Attempt + 1), Mine.Strike(Rock, 1, Pick), Attempt == 2);
		const int32 Worn = Pick.Durability;

		TestFalse(TEXT("a broken rock takes no more"), Mine.Strike(Rock, 1, Pick));
		TestFalse(TEXT("index 99"), Mine.Strike(99, 1, Pick));
		TestEq(*this, TEXT("the pick is unchanged"), Pick.Durability, Worn);
	});

	It("adds a 2-carat clarity-1 gem rock's 200 to the haul only once it is broken", [this]()
	{
		FMineRun Mine;
		FToolWear Pick(100);
		const int32 Rock = Mine.AddGemRock(1, 2, 1);
		TestEq(*this, TEXT("nothing before it breaks"), Mine.HaulValue(), 0);

		TestFalse(TEXT("1st strike"), Mine.Strike(Rock, 1, Pick));
		TestFalse(TEXT("2nd strike"), Mine.Strike(Rock, 1, Pick));
		TestTrue(TEXT("breaks on the 3rd"), Mine.Strike(Rock, 1, Pick));
		TestEq(*this, TEXT("the haul holds it now"), Mine.HaulValue(), 200);
	});

	It("digs 4 clay near water with a level 1 shovel, then 1 more dry", [this]()
	{
		FMineRun Mine;
		TestEq(*this, TEXT("near water"), Mine.DigClay(1, true), 4);
		TestEq(*this, TEXT("one dry dig"), Mine.DigClay(0, false), 1);
		TestEq(*this, TEXT("the clay count"), Mine.ClayCount(), 5);
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
