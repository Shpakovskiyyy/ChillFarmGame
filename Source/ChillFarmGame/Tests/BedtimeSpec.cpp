// How full the farmer's stamina is when a day starts, decided by the hour they went to bed.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Bedtime.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FBedtimeSpec, "ChillFarmGame.Farmer.Bedtime", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FBedtimeSpec)

void FBedtimeSpec::Define()
{
	Describe("Stamina", [this]()
	{
		It("gives 100 for going to bed at 18..21", [this]()
		{
			TestEq(*this, TEXT("18"), Bedtime::Stamina(18), 100);
			TestEq(*this, TEXT("19"), Bedtime::Stamina(19), 100);
			TestEq(*this, TEXT("20"), Bedtime::Stamina(20), 100);
			TestEq(*this, TEXT("21"), Bedtime::Stamina(21), 100);
		});

		It("gives 90 for going to bed at 22 or 23", [this]()
		{
			TestEq(*this, TEXT("22"), Bedtime::Stamina(22), 90);
			TestEq(*this, TEXT("23"), Bedtime::Stamina(23), 90);
		});

		It("gives 75 for going to bed at 0 or 1", [this]()
		{
			TestEq(*this, TEXT("0"), Bedtime::Stamina(0), 75);
			TestEq(*this, TEXT("1"), Bedtime::Stamina(1), 75);
		});

		It("gives 50 for any other hour", [this]()
		{
			for (const int32 Hour : { 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17 })
			{
				TestEq(*this, FString::Printf(TEXT("Hour %d"), Hour), Bedtime::Stamina(Hour), 50);
			}
		});
	});
}

#endif
