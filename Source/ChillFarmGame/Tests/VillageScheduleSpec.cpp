// Acceptance tests for the villager daily schedule (QWEN-188), one per example in the task.
// Pure rules, no world: day number in, clock hour in, a location out.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "VillageSchedule.h"

using namespace TileTestUtils;

// Readable value for TestEq's failure message. EVillagerLocation is a plain enum class, not a
// reflected UENUM, so UEnum::GetValueAsString cannot name it. It sits in the enum's own namespace
// so argument-dependent lookup finds it; the public header deliberately does not, because only
// tests need it.
namespace VillageSchedule
{
	inline FString ToTestString(EVillagerLocation InLocation)
	{
		switch (InLocation)
		{
			case EVillagerLocation::Home:   return TEXT("Home");
			case EVillagerLocation::Work:   return TEXT("Work");
			case EVillagerLocation::Square: return TEXT("Square");
			default:                         return TEXT("Invalid");
		}
	}
}

BEGIN_DEFINE_SPEC(FVillageScheduleSpec, "ChillFarmGame.Farming.VillageSchedule", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FVillageScheduleSpec)

namespace VillageScheduleSpecPrivate
{
	// Arrays have no TestEq overload, so compare the count and then each element by hand.
	template <typename ValueType>
	bool CheckList(FAutomationTestBase& Test, const FString& What, const TArray<ValueType>& Actual, const TArray<ValueType>& Expected)
	{
		if (!TestEq(Test, What + TEXT(" count"), Actual.Num(), Expected.Num())) return false;

		bool bAllEqual = true;
		for (int32 Index = 0; Index < Expected.Num(); ++Index)
		{
			bAllEqual &= TestEq(Test, FString::Printf(TEXT("%s [%d]"), *What, Index), Actual[Index], Expected[Index]);
		}
		return bAllEqual;
	}
}

void FVillageScheduleSpec::Define()
{
	using namespace VillageScheduleSpecPrivate;

	It("Keeper on day 2 follows the daily schedule", [this]()
	{
		TestEq(*this, TEXT("8.9"), VillageSchedule::GetPlace(0, 2, 8.9f, false, FShopHours()), VillageSchedule::EVillagerLocation::Home);
		TestEq(*this, TEXT("9.0"), VillageSchedule::GetPlace(0, 2, 9.0f, false, FShopHours()), VillageSchedule::EVillagerLocation::Work);
		TestEq(*this, TEXT("10"), VillageSchedule::GetPlace(0, 2, 10.f, false, FShopHours()), VillageSchedule::EVillagerLocation::Work);
		TestEq(*this, TEXT("12"), VillageSchedule::GetPlace(0, 2, 12.f, false, FShopHours()), VillageSchedule::EVillagerLocation::Square);
		TestEq(*this, TEXT("13"), VillageSchedule::GetPlace(0, 2, 13.f, false, FShopHours()), VillageSchedule::EVillagerLocation::Work);
		TestEq(*this, TEXT("17"), VillageSchedule::GetPlace(0, 2, 17.f, false, FShopHours()), VillageSchedule::EVillagerLocation::Square);
		TestEq(*this, TEXT("20"), VillageSchedule::GetPlace(0, 2, 20.f, false, FShopHours()), VillageSchedule::EVillagerLocation::Home);
	});

	It("Keeper on day 2, raining: works at lunch, home in the evening", [this]()
	{
		TestEq(*this, TEXT("12 raining"), VillageSchedule::GetPlace(0, 2, 12.f, true, FShopHours()), VillageSchedule::EVillagerLocation::Work);
		TestEq(*this, TEXT("18 raining"), VillageSchedule::GetPlace(0, 2, 18.f, true, FShopHours()), VillageSchedule::EVillagerLocation::Home);
	});

	It("Keeper on day 7, the closed weekday", [this]()
	{
		TestEq(*this, TEXT("10, dry"), VillageSchedule::GetPlace(0, 7, 10.f, false, FShopHours()), VillageSchedule::EVillagerLocation::Square);
		TestEq(*this, TEXT("16, dry"), VillageSchedule::GetPlace(0, 7, 16.f, false, FShopHours()), VillageSchedule::EVillagerLocation::Home);
		TestEq(*this, TEXT("10, raining"), VillageSchedule::GetPlace(0, 7, 10.f, true, FShopHours()), VillageSchedule::EVillagerLocation::Home);
	});

	It("Day 1 at 10: the Keeper is at home for the birthday", [this]()
	{
		TestEq(*this, TEXT("Keeper day 1 at 10"), VillageSchedule::GetPlace(0, 1, 10.f, false, FShopHours()), VillageSchedule::EVillagerLocation::Home);
		TestEq(*this, TEXT("Blacksmith day 1 at 10"), VillageSchedule::GetPlace(2, 1, 10.f, false, FShopHours()), VillageSchedule::EVillagerLocation::Work);
	});

	It("Day 38 at 10: the SeedSeller is at home for the birthday", [this]()
	{
		TestEq(*this, TEXT("SeedSeller day 38 at 10"), VillageSchedule::GetPlace(1, 38, 10.f, false, FShopHours()), VillageSchedule::EVillagerLocation::Home);
		TestEq(*this, TEXT("Keeper day 38 at 10"), VillageSchedule::GetPlace(0, 38, 10.f, false, FShopHours()), VillageSchedule::EVillagerLocation::Work);
	});

	It("Those without a shop work on dry days and stay in when it rains", [this]()
	{
		for (int32 Villager = 0; Villager < VillageSchedule::VillagerCount; ++Villager)
		{
			const auto Rainy = Villager < VillageSchedule::ShopkeeperCount ? VillageSchedule::EVillagerLocation::Work : VillageSchedule::EVillagerLocation::Home;
			TestEq(*this, TEXT("10, dry"), VillageSchedule::GetPlace(Villager, 2, 10.f, false, FShopHours()), VillageSchedule::EVillagerLocation::Work);
			TestEq(*this, TEXT("10, raining"), VillageSchedule::GetPlace(Villager, 2, 10.f, true, FShopHours()), Rainy);
			TestEq(*this, TEXT("12, raining"), VillageSchedule::GetPlace(Villager, 2, 12.f, true, FShopHours()), Rainy);
		}
	});

	It("InSquare on day 2 at 12", [this]()
	{
		const TArray<int32> DryAll = { 0, 1, 2, 3, 4, 5 };
		const TArray<int32> RainingNone = {};
		CheckList(*this, TEXT("day 2, 12, dry"), VillageSchedule::InSquare(2, 12.f, false), DryAll);
		CheckList(*this, TEXT("day 2, 12, raining"), VillageSchedule::InSquare(2, 12.f, true), RainingNone);
	});
}

#endif
