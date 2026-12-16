// The sprinting rule: stamina cost, speed multiplier and recovery.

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
		It("drains 5 stamina per second and gives the 1.6 multiplier", [this]()
		{
			CheckStep(*this, TEXT("50 sprint 1s"), 50.f, true, 1.f, 45.f, 1.6f);
			CheckStep(*this, TEXT("50 sprint 0s"), 50.f, true, 0.f, 50.f, 1.6f);
		});

		It("drains exactly to the 10 stamina it needs and no lower", [this]()
		{
			CheckStep(*this, TEXT("10 sprint 2s"), 10.f, true, 2.f, 0.f, 1.6f);
			CheckStep(*this, TEXT("10 sprint 5s drains no further"), 10.f, true, 5.f, 0.f, 1.6f);
		});
	});

	Describe("Sprinting without enough stamina", [this]()
	{
		It("recovers instead and keeps the 1.0 multiplier", [this]()
		{
			CheckStep(*this, TEXT("9.9 sprint 1s"), 9.9f, true, 1.f, 11.9f, 1.f);
			CheckStep(*this, TEXT("3 sprint 1s"), 3.f, true, 1.f, 5.f, 1.f);
			CheckStep(*this, TEXT("0 sprint 1s"), 0.f, true, 1.f, 2.f, 1.f);
		});
	});

	Describe("Not sprinting", [this]()
	{
		It("recovers 2 stamina per second", [this]()
		{
			CheckStep(*this, TEXT("50 no sprint 5s"), 50.f, false, 5.f, 60.f, 1.f);
			CheckStep(*this, TEXT("50 no sprint 0s"), 50.f, false, 0.f, 50.f, 1.f);
		});

		It("never recovers above 100", [this]()
		{
			CheckStep(*this, TEXT("99 no sprint 2s"), 99.f, false, 2.f, 100.f, 1.f);
			CheckStep(*this, TEXT("100 no sprint 5s"), 100.f, false, 5.f, 100.f, 1.f);
		});
	});

	Describe("Input clamping", [this]()
	{
		It("treats negative stamina as 0 and stamina above 100 as 100", [this]()
		{
			CheckStep(*this, TEXT("-5 no sprint 1s"), -5.f, false, 1.f, 2.f, 1.f);
			CheckStep(*this, TEXT("150 no sprint 1s"), 150.f, false, 1.f, 100.f, 1.f);
			// Clamped to 100, which is enough to sprint, so it drains from there.
			CheckStep(*this, TEXT("150 sprint 1s"), 150.f, true, 1.f, 95.f, 1.6f);
		});
	});
}

#endif
