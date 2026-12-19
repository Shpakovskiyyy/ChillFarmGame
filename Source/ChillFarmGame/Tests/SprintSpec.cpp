// The sprinting rule: energy cost and speed multiplier.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Sprint.h"

using namespace TileTestUtils;

namespace SprintSpecPrivate
{
	constexpr float FloatTolerance = 0.001f;

	// Runs one step and checks both numbers with a float tolerance.
	bool CheckStep(FAutomationTestBase& Test, const FString& What, float InStamina, bool bInWantsSprint, float InDeltaSeconds,
		float ExpectedStamina, float ExpectedMultiplier)
	{
		const auto Result = Sprint::Step(InStamina, bInWantsSprint, InDeltaSeconds);
		const bool bStaminaOk = FMath::IsNearlyEqual(Result.Stamina, ExpectedStamina, FloatTolerance);
		const bool bSpeedOk = FMath::IsNearlyEqual(Result.SpeedMultiplier, ExpectedMultiplier, FloatTolerance);
		if (bStaminaOk && bSpeedOk) return true;

		Test.AddError(FString::Printf(TEXT("%s: Expected (%f, %f), got (%f, %f)"), *What,
			ExpectedStamina, ExpectedMultiplier, Result.Stamina, Result.SpeedMultiplier));
		return false;
	}
}

using namespace SprintSpecPrivate;

BEGIN_DEFINE_SPEC(FSprintSpec, "ChillFarmGame.Farmer.Sprint", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FSprintSpec)

void FSprintSpec::Define()
{
	Describe("Sprinting with enough stamina", [this]()
	{
		It("drains half a point per second and gives the 1.6 multiplier", [this]()
		{
			CheckStep(*this, TEXT("50 sprint 1s"), 50.f, true, 1.f, 49.5f, 1.6f);
			CheckStep(*this, TEXT("50 sprint 0s"), 50.f, true, 0.f, 50.f, 1.6f);
			CheckStep(*this, TEXT("150 sprint 2s: no upper limit of its own"), 150.f, true, 2.f, 149.f, 1.6f);
		});

		It("starts at exactly 10 and never drains below 0", [this]()
		{
			CheckStep(*this, TEXT("10 sprint 2s"), 10.f, true, 2.f, 9.f, 1.6f);
			CheckStep(*this, TEXT("10 sprint 30s"), 10.f, true, 30.f, 0.f, 1.6f);
		});
	});

	Describe("Not sprinting", [this]()
	{
		It("keeps the stamina and the 1.0 multiplier when there is too little", [this]()
		{
			CheckStep(*this, TEXT("9.9 sprint 1s"), 9.9f, true, 1.f, 9.9f, 1.f);
			CheckStep(*this, TEXT("0 sprint 1s"), 0.f, true, 1.f, 0.f, 1.f);
		});

		It("does not give stamina back", [this]()
		{
			CheckStep(*this, TEXT("50 no sprint 5s"), 50.f, false, 5.f, 50.f, 1.f);
			CheckStep(*this, TEXT("-5 counts as 0"), -5.f, false, 1.f, 0.f, 1.f);
		});
	});
}

#endif
