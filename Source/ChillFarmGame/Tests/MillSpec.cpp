// How much flour a batch of wheat yields at the mill.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Mill.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FMillSpec, "ChillFarmGame.Farming.Mill", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FMillSpec)

void FMillSpec::Define()
{
	Describe("Grind", [this]()
	{
		It("turns every 3 wheat into 2 flour and leaves the rest", [this]()
		{
			const struct FMillSpecCase { int32 InWheat; int32 ExpectedFlour; int32 ExpectedLeftover; } Cases[] =
			{
				{ 0, 0, 0 },
				{ 2, 0, 2 },
				{ 3, 2, 0 },
				{ 7, 4, 1 },
				{ -1, 0, 0 },
			};
			for (const auto& Case : Cases)
			{
				const Mill::FMillResult Result = Mill::Grind(Case.InWheat);
				TestEq(*this, FString::Printf(TEXT("Flour for %d wheat"), Case.InWheat), Result.Flour, Case.ExpectedFlour);
				TestEq(*this, FString::Printf(TEXT("Leftover for %d wheat"), Case.InWheat), Result.Leftover, Case.ExpectedLeftover);
			}
		});
	});
}

#endif
