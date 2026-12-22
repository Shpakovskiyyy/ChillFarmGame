// Specs for clicks on things (D56): through what the world fill grew, not through anything else.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "ClickTrace.h"

#include "Components/BoxComponent.h"
#include "Helpers/PCGHelpers.h"

BEGIN_DEFINE_SPEC(FClickTraceSpec, "ChillFarmGame.Player.ClickTrace", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FClickTraceSpec)

void FClickTraceSpec::Define()
{
	Describe("IsWild", [this]()
	{
		It("knows what the world fill grew", [this]()
		{
			auto* Box = NewObject<UBoxComponent>();
			TestFalse(TEXT("A wall"), ClickTrace::IsWild(Box));
			Box->ComponentTags.Add(PCGHelpers::DefaultPCGTag);
			TestTrue(TEXT("A tree"), ClickTrace::IsWild(Box));
			TestFalse(TEXT("Nothing"), ClickTrace::IsWild(nullptr));
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
