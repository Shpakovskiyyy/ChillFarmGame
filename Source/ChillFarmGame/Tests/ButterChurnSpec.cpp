// How much butter a batch of milk makes.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "ButterChurn.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FButterChurnSpec, "ChillFarmGame.Farming.ButterChurn", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FButterChurnSpec)

void FButterChurnSpec::Define()
{
	Describe("Butter", [this]()
	{
		It("is one butter per full 3 litres", [this]()
		{
			TestEq(*this, TEXT("0 litres"), ButterChurn::Butter(0), 0);
			TestEq(*this, TEXT("2 litres"), ButterChurn::Butter(2), 0);
			TestEq(*this, TEXT("3 litres"), ButterChurn::Butter(3), 1);
			TestEq(*this, TEXT("10 litres"), ButterChurn::Butter(10), 3);
		});

		It("counts negative litres as 0", [this]()
		{
			TestEq(*this, TEXT("-4 litres"), ButterChurn::Butter(-4), 0);
			TestEq(*this, TEXT("-100 litres"), ButterChurn::Butter(-100), 0);
		});
	});

	Describe("Leftover", [this]()
	{
		It("is the litres below a full butter", [this]()
		{
			TestEq(*this, TEXT("10 litres"), ButterChurn::Leftover(10), 1);
			TestEq(*this, TEXT("2 litres"), ButterChurn::Leftover(2), 2);
			TestEq(*this, TEXT("0 litres"), ButterChurn::Leftover(0), 0);
			TestEq(*this, TEXT("3 litres"), ButterChurn::Leftover(3), 0);
		});

		It("counts negative litres as 0", [this]()
		{
			TestEq(*this, TEXT("-4 litres"), ButterChurn::Leftover(-4), 0);
			TestEq(*this, TEXT("-100 litres"), ButterChurn::Leftover(-100), 0);
		});
	});

	Describe("Seconds", [this]()
	{
		It("is 20 seconds per butter", [this]()
		{
			TestEq(*this, TEXT("10 litres"), ButterChurn::Seconds(10), 60);
			TestEq(*this, TEXT("2 litres"), ButterChurn::Seconds(2), 0);
			TestEq(*this, TEXT("0 litres"), ButterChurn::Seconds(0), 0);
			TestEq(*this, TEXT("3 litres"), ButterChurn::Seconds(3), 20);
		});

		It("counts negative litres as 0", [this]()
		{
			TestEq(*this, TEXT("-4 litres"), ButterChurn::Seconds(-4), 0);
		});
	});
}

#endif
