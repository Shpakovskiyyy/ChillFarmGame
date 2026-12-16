// Item stack limits for the farmer's storage.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "StorageStacks.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FStorageStacksSpec, "ChillFarmGame.Farmer.StorageStacks", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FStorageStacksSpec)

void FStorageStacksSpec::Define()
{
	Describe("Add", [this]()
	{
		It("fills up to MaxStack and returns the leftover", [this]()
		{
			const auto Full = StorageStacks::Add(90, 20);
			TestEq(*this, TEXT("Count fills to the limit"), Full.Count, StorageStacks::MaxStack);
			TestEq(*this, TEXT("Leftover"), Full.Leftover, 11);

			const auto Empty = StorageStacks::Add(0, 5);
			TestEq(*this, TEXT("Empty stack count"), Empty.Count, 5);
			TestEq(*this, TEXT("Empty stack leftover"), Empty.Leftover, 0);
		});

		It("treats a negative amount as 0", [this]()
		{
			const auto Negative = StorageStacks::Add(50, -3);
			TestEq(*this, TEXT("Count unchanged"), Negative.Count, 50);
			TestEq(*this, TEXT("No leftover"), Negative.Leftover, 0);
		});

		It("leaves a stack above the limit as it is", [this]()
		{
			const auto Overfull = StorageStacks::Add(120, 5);
			TestEq(*this, TEXT("Count unchanged"), Overfull.Count, 120);
			TestEq(*this, TEXT("Whole amount is leftover"), Overfull.Leftover, 5);
		});
	});

	Describe("GetSlotsNeeded", [this]()
	{
		It("rounds count / MaxStack up, and 0 or less is 0", [this]()
		{
			TestEq(*this, TEXT("Negative"), StorageStacks::GetSlotsNeeded(-5), 0);
			TestEq(*this, TEXT("Zero"), StorageStacks::GetSlotsNeeded(0), 0);
			TestEq(*this, TEXT("One"), StorageStacks::GetSlotsNeeded(1), 1);
			TestEq(*this, TEXT("Exactly a stack"), StorageStacks::GetSlotsNeeded(99), 1);
			TestEq(*this, TEXT("One over a stack"), StorageStacks::GetSlotsNeeded(100), 2);
			TestEq(*this, TEXT("One under three stacks"), StorageStacks::GetSlotsNeeded(199), 3);
		});
	});
}

#endif
