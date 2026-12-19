// What wine is worth after ageing in the cellar.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "WineCellar.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FWineCellarSpec, "ChillFarmGame.Farming.WineCellar", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FWineCellarSpec)

void FWineCellarSpec::Define()
{
	Describe("Value", [this]()
	{
		It("is unchanged before a full week has passed", [this]()
		{
			TestEq(*this, TEXT("no days"), WineCellar::Value(100, 0), 100);
			TestEq(*this, TEXT("6 days"), WineCellar::Value(100, 6), 100);
		});

		It("adds 10 percent per full 7 days", [this]()
		{
			TestEq(*this, TEXT("7 days"), WineCellar::Value(100, 7), 110);
			TestEq(*this, TEXT("14 days"), WineCellar::Value(55, 14), 66);
		});

		It("caps the bonus at 50 percent", [this]()
		{
			TestEq(*this, TEXT("35 days"), WineCellar::Value(100, 35), 150);
			TestEq(*this, TEXT("100 days"), WineCellar::Value(100, 100), 150);
		});

		It("treats a negative price as 0", [this]()
		{
			TestEq(*this, TEXT("negative price"), WineCellar::Value(-5, 7), 0);
			TestEq(*this, TEXT("zero price"), WineCellar::Value(0, 7), 0);
		});

		It("treats negative days as 0", [this]()
		{
			TestEq(*this, TEXT("negative days"), WineCellar::Value(100, -3), 100);
		});
	});
}

#endif
