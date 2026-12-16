// Progress towards a quest goal.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Quests.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FQuestsSpec, "ChillFarmGame.Farming.Quests", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FQuestsSpec)

void FQuestsSpec::Define()
{
	Describe("Constructor", [this]()
	{
		It("clamps the target to at least 1", [this]()
		{
			const FQuestProgress Five(5);
			TestEq(*this, TEXT("Target 5"), Five.Target, 5);
			TestEq(*this, TEXT("Target 0"), FQuestProgress(0).Target, 1);
			TestEq(*this, TEXT("Target -4"), FQuestProgress(-4).Target, 1);
		});
	});

	Describe("Advance", [this]()
	{
		It("ignores an amount of 0 or less", [this]()
		{
			FQuestProgress Quest(5);
			Quest.Advance(2);
			Quest.Advance(-3);
			Quest.Advance(0);
			TestEq(*this, TEXT("Progress after 2, -3 and 0"), Quest.Progress, 2);
			TestFalse(TEXT("Not complete"), Quest.IsComplete());
		});

		It("never goes past the target", [this]()
		{
			FQuestProgress Quest(5);
			Quest.Advance(2);
			Quest.Advance(10);
			TestEq(*this, TEXT("Progress clamped to target"), Quest.Progress, 5);
			TestTrue(TEXT("Complete"), Quest.IsComplete());
		});
	});

	Describe("Fraction", [this]()
	{
		It("is progress divided by target, 0..1", [this]()
		{
			FQuestProgress Quest(5);
			Quest.Advance(2);
			TestEq(*this, TEXT("Progress after 2"), Quest.Progress, 2);
			TestTrue(FString::Printf(TEXT("Fraction %.4f of 0.4"), Quest.Fraction()), FMath::IsNearlyEqual(Quest.Fraction(), 0.4f));
			TestFalse(TEXT("Not complete at 2 of 5"), Quest.IsComplete());

			Quest.Advance(10);
			TestTrue(FString::Printf(TEXT("Fraction %.4f of 1"), Quest.Fraction()), FMath::IsNearlyEqual(Quest.Fraction(), 1.f));
			TestTrue(TEXT("Complete after overshoot"), Quest.IsComplete());
		});

		It("is 1 at once for a clamped target", [this]()
		{
			for (const int32 Requested : { 0, -4 })
			{
				FQuestProgress Quest(Requested);
				TestEq(*this, TEXT("Clamped target"), Quest.Target, 1);
				TestFalse(TEXT("Not complete before advancing"), Quest.IsComplete());
				Quest.Advance(1);
				TestTrue(TEXT("Complete after one step"), Quest.IsComplete());
			}
		});
	});
}

#endif
