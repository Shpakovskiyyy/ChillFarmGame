// How much clay one dig gives.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "ClayDig.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FClayDigSpec, "ChillFarmGame.Resources.ClayDig", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FClayDigSpec)

void FClayDigSpec::Define()
{
	Describe("Clay", [this]()
	{
		It("gives 1 plus the shovel level", [this]()
		{
			TestEq(*this, TEXT("Level 0, dry"), ClayDig::Clay(0, false), 1);
			TestEq(*this, TEXT("Level 2, dry"), ClayDig::Clay(2, false), 3);
			TestEq(*this, TEXT("Level 3, dry"), ClayDig::Clay(3, false), 4);
		});

		It("doubles near water", [this]()
		{
			TestEq(*this, TEXT("Level 0, near water"), ClayDig::Clay(0, true), 2);
			TestEq(*this, TEXT("Level 2, near water"), ClayDig::Clay(2, true), 6);
			TestEq(*this, TEXT("Level 3, near water"), ClayDig::Clay(3, true), 8);
		});

		It("clamps a level outside 0..3", [this]()
		{
			TestEq(*this, TEXT("Negative level, dry"), ClayDig::Clay(-1, false), 1);
			TestEq(*this, TEXT("Very negative level, near water"), ClayDig::Clay(-100, true), 2);
			TestEq(*this, TEXT("Level above 3, dry"), ClayDig::Clay(9, false), 4);
			TestEq(*this, TEXT("Level above 3, near water"), ClayDig::Clay(9, true), 8);
		});
	});
}

#endif
