// How paths appear and heal over days of walking (the table in Docs/CraftingPlan.md).

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "PathWearMap.h"

using namespace TileTestUtils;

namespace PathWearMapSpecPrivate
{
	const FIntPoint WalkedTile(4, 2);

	// The first day the tile is trodden after this many passes a day, 0 when it never is.
	int32 FindTroddenDay(int32 InPasses)
	{
		constexpr int32 LongTime = 200;
		FPathWearMap Wear;
		for (int32 Day = 1; Day <= LongTime; ++Day)
		{
			for (int32 Pass = 0; Pass < InPasses; ++Pass) if (Wear.Step(WalkedTile)) return Day;
			Wear.PassNight();
		}
		return 0;
	}
}


BEGIN_DEFINE_SPEC(FPathWearMapSpec, "ChillFarmGame.Farming.PathWearMap", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FPathWearMapSpec)

void FPathWearMapSpec::Define()
{
	using namespace PathWearMapSpecPrivate;

	It("treads a path as fast as it is used", [this]()
	{
		TestEq(*this, TEXT("12 passes a day"), FindTroddenDay(12), 2);
		TestEq(*this, TEXT("4 passes a day"), FindTroddenDay(4), 9);
		TestEq(*this, TEXT("2 passes a day: never"), FindTroddenDay(2), 0);
	});

	It("heals a fully worn tile after 41 nights and forgets it at 0", [this]()
	{
		FPathWearMap Wear;
		Wear.Set(WalkedTile, 250);
		TestEq(*this, TEXT("Cut to the maximum"), Wear.Get(WalkedTile), 100);

		for (int32 Night = 0; Night < 40; ++Night) TestFalse(TEXT("Nothing healed yet"), Wear.PassNight());
		TestTrue(TEXT("Still trodden after 40"), Wear.IsTrodden(WalkedTile));
		TestTrue(TEXT("The 41st heals it"), Wear.PassNight());
		TestFalse(TEXT("Not trodden"), Wear.IsTrodden(WalkedTile));

		for (int32 Night = 0; Night < 9; ++Night) Wear.PassNight();
		TestEq(*this, TEXT("Gone from the map"), Wear.GetAll().Num(), 0);
	});

	It("forgets a tile that is built on", [this]()
	{
		FPathWearMap Wear;
		Wear.Set(WalkedTile, 30);
		TestTrue(TEXT("Was trodden"), Wear.Clear(WalkedTile));
		TestFalse(TEXT("Nothing left to clear"), Wear.Clear(WalkedTile));
		TestEq(*this, TEXT("No wear"), Wear.Get(WalkedTile), 0);
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
