// How many litres of milk an animal gives in a day.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "MilkYield.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FMilkYieldSpec, "ChillFarmGame.Farming.MilkYield", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FMilkYieldSpec)

void FMilkYieldSpec::Define()
{
	Describe("Litres", [this]()
	{
		It("gives the base yield for a fed animal with no hearts", [this]()
		{
			TestEq(*this, TEXT("0 hearts, fed"), MilkYield::Litres(0, true, false), 4);
		});

		It("adds one litre per whole third of a heart", [this]()
		{
			TestEq(*this, TEXT("3 hearts, fed"), MilkYield::Litres(3, true, false), 5);
			TestEq(*this, TEXT("10 hearts, fed"), MilkYield::Litres(10, true, false), 7);
		});

		It("adds one litre for brushing", [this]()
		{
			TestEq(*this, TEXT("10 hearts, fed, brushed"), MilkYield::Litres(10, true, true), 8);
			TestEq(*this, TEXT("0 hearts, fed, brushed"), MilkYield::Litres(0, true, true), 5);
		});

		It("gives nothing when the animal is not fed, whatever else", [this]()
		{
			TestEq(*this, TEXT("10 hearts, not fed, brushed"), MilkYield::Litres(10, false, true), 0);
			TestEq(*this, TEXT("10 hearts, not fed"), MilkYield::Litres(10, false, false), 0);
		});

		It("counts hearts above 10 as 10", [this]()
		{
			TestEq(*this, TEXT("20 hearts, fed"), MilkYield::Litres(20, true, false), 7);
			TestEq(*this, TEXT("100 hearts, fed"), MilkYield::Litres(100, true, false), 7);
		});

		It("counts hearts below 0 as 0", [this]()
		{
			TestEq(*this, TEXT("-5 hearts, fed, brushed"), MilkYield::Litres(-5, true, true), 5);
			TestEq(*this, TEXT("-5 hearts, fed"), MilkYield::Litres(-5, true, false), 4);
		});
	});
}

#endif
