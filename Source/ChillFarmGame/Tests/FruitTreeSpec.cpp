// The fruit tree's night: when a tree starts to bear and how fast it bears.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "FruitTree.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FFFruitTreeSpec, "ChillFarmGame.Crops.FruitTree", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FFFruitTreeSpec)

void FFFruitTreeSpec::Define()
{
	It("bears nothing while young, and counts its first day at MatureAge", [this]()
	{
		FFruitTreeState Tree;
		for (int32 i = 0; i < 27; ++i) FruitTree::NextDay(Tree, true);
		TestEq(*this, TEXT("Age after 27 days"), Tree.Age, 27);
		TestEq(*this, TEXT("Fruit after 27 days"), Tree.Fruit, 0);
		TestEq(*this, TEXT("Days after 27 days"), Tree.DaysSinceFruit, 0);

		FruitTree::NextDay(Tree, true);
		TestEq(*this, TEXT("Age after 28 days"), Tree.Age, 28);
		TestEq(*this, TEXT("Fruit after 28 days"), Tree.Fruit, 0);
		TestEq(*this, TEXT("Days after 28 days"), Tree.DaysSinceFruit, 1);
	});

	It("bears one fruit every DaysPerFruit nights in season, up to MaxFruit", [this]()
	{
		FFruitTreeState Tree;
		for (int32 Day = 1; Day <= 45; ++Day)
		{
			FruitTree::NextDay(Tree, true);
			switch (Day)
			{
			case 30: TestEq(*this, TEXT("Fruit at day 30"), Tree.Fruit, 1); break;
			case 33: TestEq(*this, TEXT("Fruit at day 33"), Tree.Fruit, 2); break;
			case 36: TestEq(*this, TEXT("Fruit at day 36"), Tree.Fruit, 3); break;
			case 45: TestEq(*this, TEXT("Fruit at day 45"), Tree.Fruit, 3); break;
			default: break;
			}
		}
		TestEq(*this, TEXT("Age at day 45"), Tree.Age, 45);
	});

	It("Pick takes all the fruit and leaves none", [this]()
	{
		FFruitTreeState Tree;
		for (int32 i = 0; i < 36; ++i) FruitTree::NextDay(Tree, true);
		TestEq(*this, TEXT("First Pick"), FruitTree::Pick(Tree), 3);
		TestEq(*this, TEXT("Fruit after Pick"), Tree.Fruit, 0);
		TestEq(*this, TEXT("Second Pick"), FruitTree::Pick(Tree), 0);
	});

	It("loses its fruit and its count when a mature tree meets one night out of season", [this]()
	{
		FFruitTreeState Tree;
		Tree.Age = 40;
		Tree.Fruit = 2;
		Tree.DaysSinceFruit = 1;
		FruitTree::NextDay(Tree, false);
		TestEq(*this, TEXT("Age"), Tree.Age, 41);
		TestEq(*this, TEXT("Fruit"), Tree.Fruit, 0);
		TestEq(*this, TEXT("Days"), Tree.DaysSinceFruit, 0);
	});
}

#endif
