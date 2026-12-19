// What smoking adds to a raw good's value.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "SmokeHouse.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FSmokeHouseSpec, "ChillFarmGame.Farming.SmokeHouse", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FSmokeHouseSpec)

void FSmokeHouseSpec::Define()
{
	Describe("Value", [this]()
	{
		It("is the raw value under 4 hours", [this]()
		{
			TestEq(*this, TEXT("0 hours"), SmokeHouse::Value(100, 0), 100);
			TestEq(*this, TEXT("3 hours"), SmokeHouse::Value(100, 3), 100);
		});

		It("pays raw * 3 / 2 from 4 hours", [this]()
		{
			TestEq(*this, TEXT("4 hours"), SmokeHouse::Value(100, 4), 150);
			TestEq(*this, TEXT("11 hours"), SmokeHouse::Value(100, 11), 150);
			TestEq(*this, TEXT("odd raw value"), SmokeHouse::Value(25, 5), 37);
		});

		It("pays raw * 2 from 12 hours", [this]()
		{
			TestEq(*this, TEXT("12 hours"), SmokeHouse::Value(100, 12), 200);
		});

		It("counts a negative raw value as 0", [this]()
		{
			TestEq(*this, TEXT("negative, 12 hours"), SmokeHouse::Value(-10, 12), 0);
			TestEq(*this, TEXT("negative, 4 hours"), SmokeHouse::Value(-10, 4), 0);
			TestEq(*this, TEXT("negative, 0 hours"), SmokeHouse::Value(-10, 0), 0);
		});
	});
}

#endif
