// The orchard as the design examples demand: planting rejects duplicates, nights bear fruit by the
// season mask, winter clears it, PickAll counts per kind, and a save/load continues where it left off.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Orchard.h"
#include "FarmCalendar.h"
#include "ShopStock.h"

using namespace TileTestUtils;

namespace OrchardAcceptanceSpecPrivate
{
	// Day 29 is the first day of Summer, day 85 the first of Winter.
	inline constexpr int32 OrchardAcceptanceSummerFirstDay = FarmCalendar::DaysPerSeason + 1;
	inline constexpr int32 OrchardAcceptanceWinterFirstDay = FarmCalendar::DaysPerSeason * (FarmCalendar::SeasonsPerYear - 1) + 1;

	// The mask the examples give an Apple tree: Summer and Autumn (6).
	inline uint8 OrchardAcceptanceSummerAutumnMask() { return static_cast<uint8>(ShopStock::SeasonBit(EFarmSeason::Summer) | ShopStock::SeasonBit(EFarmSeason::Autumn)); }

	inline const FIntPoint OrchardAcceptanceTileA(1, 1);
	inline const FIntPoint OrchardAcceptanceTileB(2, 1);
	inline const FIntPoint OrchardAcceptanceTileC(3, 1);
}

struct FOrchardAcceptanceFarm
{
	FOrchard Orchard;

	// The nights of the days InFirstDay .. InFirstDay + InCount - 1, in order.
	void Nights(int32 InFirstDay, int32 InCount)
	{
		for (int32 NightIndex = 0; NightIndex < InCount; ++NightIndex) Orchard.Night(InFirstDay + NightIndex);
	}
};

BEGIN_DEFINE_SPEC(FFOrchardAcceptanceSpec, "ChillFarmGame.Crops.Orchard.Acceptance", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FFOrchardAcceptanceSpec)

void FFOrchardAcceptanceSpec::Define()
{
	using namespace OrchardAcceptanceSpecPrivate;

	It("bears by its season mask: 0 after 29 nights, 1 after 30, 3 after 36, capped after 45", [this]()
	{
		FOrchardAcceptanceFarm Farm;
		TestEq(*this, TEXT("Plant"), Farm.Orchard.Plant(OrchardAcceptanceTileA, EOrchardFruit::Apple, OrchardAcceptanceSummerAutumnMask()), true);

		Farm.Nights(OrchardAcceptanceSummerFirstDay, 29);
		TestEq(*this, TEXT("Fruit after 29 nights"), Farm.Orchard.FruitAt(OrchardAcceptanceTileA), 0);

		Farm.Nights(OrchardAcceptanceSummerFirstDay + 29, 1);
		TestEq(*this, TEXT("Fruit after 30 nights"), Farm.Orchard.FruitAt(OrchardAcceptanceTileA), 1);

		Farm.Nights(OrchardAcceptanceSummerFirstDay + 30, 6);
		TestEq(*this, TEXT("Fruit after 36 nights"), Farm.Orchard.FruitAt(OrchardAcceptanceTileA), 3);

		Farm.Nights(OrchardAcceptanceSummerFirstDay + 36, 9);
		TestEq(*this, TEXT("Fruit after 45 nights"), Farm.Orchard.FruitAt(OrchardAcceptanceTileA), 3);
	});

	It("the night of day 85 (Winter) leaves a Summer-Autumn tree with no fruit", [this]()
	{
		FOrchardAcceptanceFarm Farm;
		Farm.Orchard.Plant(OrchardAcceptanceTileA, EOrchardFruit::Apple, OrchardAcceptanceSummerAutumnMask());
		Farm.Nights(OrchardAcceptanceSummerFirstDay, 36);
		TestEq(*this, TEXT("Fruit before winter"), Farm.Orchard.FruitAt(OrchardAcceptanceTileA), 3);

		Farm.Orchard.Night(OrchardAcceptanceWinterFirstDay);
		TestEq(*this, TEXT("Fruit after the night of day 85"), Farm.Orchard.FruitAt(OrchardAcceptanceTileA), 0);
	});

	It("rejects a second tree on a tile and a planting of None", [this]()
	{
		FOrchardAcceptanceFarm Farm;
		TestEq(*this, TEXT("First Plant"), Farm.Orchard.Plant(OrchardAcceptanceTileA, EOrchardFruit::Apple, OrchardAcceptanceSummerAutumnMask()), true);
		TestEq(*this, TEXT("Second Plant on the same tile"), Farm.Orchard.Plant(OrchardAcceptanceTileA, EOrchardFruit::Pear, OrchardAcceptanceSummerAutumnMask()), false);
		TestEq(*this, TEXT("Plant with None"), Farm.Orchard.Plant(OrchardAcceptanceTileB, EOrchardFruit::None, 0), false);
		TestEq(*this, TEXT("Trees after the rejected plantings"), Farm.Orchard.GetSave().Trees.Num(), 1);
	});

	It("PickAll gives Apple 6 and Pear 3 from two Apple and one Pear tree, then is empty", [this]()
	{
		FOrchardAcceptanceFarm Farm;
		TestEq(*this, TEXT("Apple on A"), Farm.Orchard.Plant(OrchardAcceptanceTileA, EOrchardFruit::Apple, OrchardAcceptanceSummerAutumnMask()), true);
		TestEq(*this, TEXT("Apple on B"), Farm.Orchard.Plant(OrchardAcceptanceTileB, EOrchardFruit::Apple, OrchardAcceptanceSummerAutumnMask()), true);
		TestEq(*this, TEXT("Pear on C"), Farm.Orchard.Plant(OrchardAcceptanceTileC, EOrchardFruit::Pear, OrchardAcceptanceSummerAutumnMask()), true);
		Farm.Nights(OrchardAcceptanceSummerFirstDay, 36);

		const auto Picked = Farm.Orchard.PickAll();
		TestEq(*this, TEXT("Kinds with fruit"), Picked.Num(), 2);
		TestEq(*this, TEXT("Apple picked"), Picked.FindRef(EOrchardFruit::Apple), 6);
		TestEq(*this, TEXT("Pear picked"), Picked.FindRef(EOrchardFruit::Pear), 3);

		TestEq(*this, TEXT("Kinds with fruit on a second PickAll"), Farm.Orchard.PickAll().Num(), 0);
	});

	It("adds different yields of the same fruit regardless of tree order", [this]()
	{
		FOrchardAcceptanceFarm Farm;
		const uint8 Mask = OrchardAcceptanceSummerAutumnMask();
		Farm.Orchard.Plant(OrchardAcceptanceTileA, EOrchardFruit::Apple, Mask);
		Farm.Nights(29, 6);
		Farm.Orchard.Plant(OrchardAcceptanceTileB, EOrchardFruit::Apple, Mask);
		Farm.Nights(35, 30);
		TestEq(*this, TEXT("Older tree"), Farm.Orchard.FruitAt(OrchardAcceptanceTileA), 3);
		TestEq(*this, TEXT("Younger tree"), Farm.Orchard.FruitAt(OrchardAcceptanceTileB), 1);
		TestEq(*this, TEXT("All apples"), Farm.Orchard.PickAll().FindRef(EOrchardFruit::Apple), 4);
	});

	It("a save loaded into a fresh orchard continues where the saved one left off", [this]()
	{
		FOrchardAcceptanceFarm Farm;
		FOrchard Loaded;
		Farm.Orchard.Plant(OrchardAcceptanceTileA, EOrchardFruit::Apple, OrchardAcceptanceSummerAutumnMask());
		Farm.Nights(OrchardAcceptanceSummerFirstDay, 30);

		Loaded.Load(Farm.Orchard.GetSave());
		TestEq(*this, TEXT("Trees after load"), Loaded.GetSave().Trees.Num(), Farm.Orchard.GetSave().Trees.Num());
		TestEq(*this, TEXT("Fruit after load"), Loaded.FruitAt(OrchardAcceptanceTileA), Farm.Orchard.FruitAt(OrchardAcceptanceTileA));

		Farm.Nights(OrchardAcceptanceSummerFirstDay + 30, 3);
		for (int32 NightIndex = 0; NightIndex < 3; ++NightIndex)
		{
			Loaded.Night(OrchardAcceptanceSummerFirstDay + 30 + NightIndex);
		}
		TestEq(*this, TEXT("Fruit of the saved farm"), Farm.Orchard.FruitAt(OrchardAcceptanceTileA), 2);
		TestEq(*this, TEXT("Fruit of the loaded orchard"), Loaded.FruitAt(OrchardAcceptanceTileA), 2);
		TestEq(*this, TEXT("Fruit matches without saving"), Loaded.FruitAt(OrchardAcceptanceTileA), Farm.Orchard.FruitAt(OrchardAcceptanceTileA));
	});

	It("PickAt takes the fruit and Remove takes the tree", [this]()
	{
		FOrchardAcceptanceFarm Farm;
		TestEq(*this, TEXT("PickAt with no tree"), Farm.Orchard.PickAt(OrchardAcceptanceTileA), 0);
		TestEq(*this, TEXT("Remove with no tree"), Farm.Orchard.Remove(OrchardAcceptanceTileA), false);

		Farm.Orchard.Plant(OrchardAcceptanceTileA, EOrchardFruit::Apple, OrchardAcceptanceSummerAutumnMask());
		Farm.Nights(OrchardAcceptanceSummerFirstDay, 36);
		TestEq(*this, TEXT("First PickAt"), Farm.Orchard.PickAt(OrchardAcceptanceTileA), 3);
		TestEq(*this, TEXT("Second PickAt"), Farm.Orchard.PickAt(OrchardAcceptanceTileA), 0);

		TestEq(*this, TEXT("Remove"), Farm.Orchard.Remove(OrchardAcceptanceTileA), true);
		TestEq(*this, TEXT("Remove again"), Farm.Orchard.Remove(OrchardAcceptanceTileA), false);
		TestEq(*this, TEXT("PickAt after Remove"), Farm.Orchard.PickAt(OrchardAcceptanceTileA), 0);
	});
}

#endif
