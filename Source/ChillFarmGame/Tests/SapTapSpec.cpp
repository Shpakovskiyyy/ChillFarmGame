// How much sap the tapped trees have collected.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "SapTap.h"

using namespace TileTestUtils;

using namespace SapTap;

BEGIN_DEFINE_SPEC(FSapTapSpec, "ChillFarmGame.Resources.SapTap", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FSapTapSpec)

void FSapTapSpec::Define()
{
	Describe("Litres", [this]()
	{
		It("gives 1 litre per tree every 2 whole days", [this]()
		{
			TestEq(*this, TEXT("1 day, 5 trees"), Litres(1, 5), 0);
			TestEq(*this, TEXT("2 days, 5 trees"), Litres(2, 5), 5);
			TestEq(*this, TEXT("5 days, 3 trees"), Litres(5, 3), 6);
		});

		It("never fills past the tank", [this]()
		{
			TestEq(*this, TEXT("40 days, 3 trees"), Litres(40, 3), TankCapacity);
		});

		It("counts negative days as 0", [this]()
		{
			TestEq(*this, TEXT("-2 days, 3 trees"), Litres(-2, 3), 0);
		});
	});
}

#endif
