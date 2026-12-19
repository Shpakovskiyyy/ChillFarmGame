// How much stamina a fall costs.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "FallStrain.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FFallStrainSpec, "ChillFarmGame.Farmer.FallStrain", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FFallStrainSpec)

void FFallStrainSpec::Define()
{
	Describe("Loss", [this]()
	{
		It("makes the first level free and each further level cost", [this]()
		{
			TestEq(*this, TEXT("0 levels"), FallStrain::Loss(0), 0);
			TestEq(*this, TEXT("1 level"), FallStrain::Loss(1), 0);
			TestEq(*this, TEXT("2 levels"), FallStrain::Loss(2), 10);
			TestEq(*this, TEXT("4 levels"), FallStrain::Loss(4), 30);
		});

		It("never costs more than the cap", [this]()
		{
			TestEq(*this, TEXT("6 levels"), FallStrain::Loss(6), 50);
			TestEq(*this, TEXT("20 levels"), FallStrain::Loss(20), 50);
		});

		It("treats negative levels as 0", [this]()
		{
			TestEq(*this, TEXT("-3 levels"), FallStrain::Loss(-3), 0);
		});
	});
}

#endif
