// Feeling cold: the coat moves the cold threshold down by ten degrees.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Chill.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FChillSpec, "ChillFarmGame.Farmer.Chill", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FChillSpec)

void FChillSpec::Define()
{
	Describe("IsCold without a coat", [this]()
	{
		It("is cold below 5 degrees and not cold at 5", [this]()
		{
			TestEq(*this, TEXT("4 degrees"), Chill::IsCold(4.f, false), true);
			TestEq(*this, TEXT("5 degrees"), Chill::IsCold(5.f, false), false);
		});

		It("is cold well below freezing", [this]()
		{
			TestEq(*this, TEXT("0 degrees"), Chill::IsCold(0.f, false), true);
			TestEq(*this, TEXT("-20 degrees"), Chill::IsCold(-20.f, false), true);
		});
	});

	Describe("IsCold with a coat", [this]()
	{
		It("is cold below -5 degrees and not cold at -5", [this]()
		{
			TestEq(*this, TEXT("-6 degrees"), Chill::IsCold(-6.f, true), true);
			TestEq(*this, TEXT("-5 degrees"), Chill::IsCold(-5.f, true), false);
		});

		It("keeps the farmer warm at temperatures that are cold without a coat", [this]()
		{
			TestEq(*this, TEXT("4 degrees"), Chill::IsCold(4.f, true), false);
			TestEq(*this, TEXT("0 degrees"), Chill::IsCold(0.f, true), false);
		});
	});
}

#endif
