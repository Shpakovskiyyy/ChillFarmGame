// Size of a caught fish: a pure rule, no world involved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "FishSize.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FFishSizeSpec, "ChillFarmGame.Resources.FishSize", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FFishSizeSpec)

void FFishSizeSpec::Define()
{
	Describe("Centimetres", [this]()
	{
		It("returns Min at roll 0 and below", [this]()
		{
			TestEq(*this, TEXT("(20, 60, 0)"), FishSize::Centimetres(20, 60, 0.f), 20);
			TestEq(*this, TEXT("(20, 60, -1)"), FishSize::Centimetres(20, 60, -1.f), 20);
		});

		It("returns Max at roll 1 and above", [this]()
		{
			TestEq(*this, TEXT("(20, 60, 1)"), FishSize::Centimetres(20, 60, 1.f), 60);
			TestEq(*this, TEXT("(20, 60, 2)"), FishSize::Centimetres(20, 60, 2.f), 60);
		});

		It("takes the middle of the range", [this]()
		{
			TestEq(*this, TEXT("(20, 60, 0.5)"), FishSize::Centimetres(20, 60, 0.5f), 40);
		});

		It("rounds down, never up", [this]()
		{
			TestEq(*this, TEXT("(10, 15, 0.5)"), FishSize::Centimetres(10, 15, 0.5f), 12);
		});
	});

	Describe("IsTrophy", [this]()
	{
		It("is true from ninety percent of the maximum", [this]()
		{
			TestEq(*this, TEXT("(54, 60)"), FishSize::IsTrophy(54, 60), true);
			TestEq(*this, TEXT("(53, 60)"), FishSize::IsTrophy(53, 60), false);
		});
	});
}

#endif
