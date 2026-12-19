// Whether a patch of crops grows a giant one.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "GiantCrop.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FGiantCropSpec, "ChillFarmGame.Crops.GiantCrop", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FGiantCropSpec)

void FGiantCropSpec::Define()
{
	Describe("CanForm", [this]()
	{
		It("forms a giant crop at the limit on a giant day", [this]()
		{
			TestEq(*this, TEXT("9 mature on day 10"), GiantCrop::CanForm(9, 10), true);
			TestEq(*this, TEXT("10 mature on day 20"), GiantCrop::CanForm(10, 20), true);
		});

		It("needs at least 9 mature crops", [this]()
		{
			TestEq(*this, TEXT("8 mature"), GiantCrop::CanForm(8, 10), false);
		});

		It("needs a positive multiple of 10", [this]()
		{
			TestEq(*this, TEXT("Day 11"), GiantCrop::CanForm(9, 11), false);
			TestEq(*this, TEXT("Day 0"), GiantCrop::CanForm(9, 0), false);
			TestEq(*this, TEXT("Day -10"), GiantCrop::CanForm(9, -10), false);
		});

		It("counts a negative crop count as 0", [this]()
		{
			TestEq(*this, TEXT("Negative count"), GiantCrop::CanForm(-3, 10), false);
		});
	});
}

#endif
