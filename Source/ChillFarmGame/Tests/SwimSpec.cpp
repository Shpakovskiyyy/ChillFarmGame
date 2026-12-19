// Water movement speed by depth.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Swim.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FSwimSpec, "ChillFarmGame.Farmer.Swim", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FSwimSpec)

void FSwimSpec::Define()
{
	Describe("SpeedFor", [this]()
	{
		It("is full speed at and above the surface, 0.6 at depth 1, 0.35 deeper", [this]()
		{
			const TPair<int32, float> Cases[] = { { -1, 1.f }, { 0, 1.f }, { 1, 0.6f }, { 2, 0.35f }, { 5, 0.35f } };
			for (const TPair<int32, float>& Case : Cases)
			{
				const float Actual = Swim::SpeedFor(Case.Key);
				TestTrue(
					FString::Printf(TEXT("Depth %d: expected %.3f, got %.3f"), Case.Key, Case.Value, Actual),
					FMath::IsNearlyEqual(Actual, Case.Value, 0.001f));
			}
		});
	});
}

#endif
