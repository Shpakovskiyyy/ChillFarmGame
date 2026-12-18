// Wool regrowth: days since the last shearing and whether the sheep was fed.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "WoolRegrowth.h"

using namespace TileTestUtils;

namespace WoolRegrowthSpecPrivate
{
	constexpr float FractionTolerance = 0.001f;

	// Equality with a tolerance for floats; TestEq needs exact ==.
	bool WoolRegrowthTestNear(FAutomationTestBase& Test, const FString& What, float Actual, float Expected)
	{
		if (FMath::IsNearlyEqual(Actual, Expected, FractionTolerance)) return true;
		Test.AddError(FString::Printf(TEXT("%s: Expected %f, got %f"), *What, Expected, Actual));
		return false;
	}
}

using namespace WoolRegrowthSpecPrivate;

BEGIN_DEFINE_SPEC(FWoolRegrowthSpec, "ChillFarmGame.Farming.WoolRegrowth", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FWoolRegrowthSpec)

void FWoolRegrowthSpec::Define()
{
	Describe("Fraction", [this]()
	{
		It("reaches 1 after the fed regrowth time and clamps both ends", [this]()
		{
			WoolRegrowthTestNear(*this, TEXT("Half of 6 fed"), WoolRegrowth::Fraction(3, true), 0.5f);
			WoolRegrowthTestNear(*this, TEXT("6 fed"), WoolRegrowth::Fraction(6, true), 1.f);
			WoolRegrowthTestNear(*this, TEXT("12 fed"), WoolRegrowth::Fraction(12, true), 1.f);
			WoolRegrowthTestNear(*this, TEXT("Negative counts as 0"), WoolRegrowth::Fraction(-2, true), 0.f);
		});

		It("takes 9 days when hungry", [this]()
		{
			WoolRegrowthTestNear(*this, TEXT("3 of 9 hungry"), WoolRegrowth::Fraction(3, false), 0.3333f);
			WoolRegrowthTestNear(*this, TEXT("6 of 9 hungry"), WoolRegrowth::Fraction(6, false), 0.6667f);
			WoolRegrowthTestNear(*this, TEXT("9 hungry"), WoolRegrowth::Fraction(9, false), 1.f);
			WoolRegrowthTestNear(*this, TEXT("12 hungry"), WoolRegrowth::Fraction(12, false), 1.f);
			WoolRegrowthTestNear(*this, TEXT("Negative hungry"), WoolRegrowth::Fraction(-2, false), 0.f);
		});
	});

	Describe("Wool", [this]()
	{
		It("gives nothing while the fleece is still growing", [this]()
		{
			TestEq(*this, TEXT("0 fed"), WoolRegrowth::Wool(0, true), 0);
			TestEq(*this, TEXT("5 fed"), WoolRegrowth::Wool(5, true), 0);
			TestEq(*this, TEXT("8 hungry"), WoolRegrowth::Wool(8, false), 0);
			TestEq(*this, TEXT("Negative hungry"), WoolRegrowth::Wool(-2, false), 0);
		});

		It("gives 2 fed and 1 hungry once the fleece is back", [this]()
		{
			TestEq(*this, TEXT("6 fed"), WoolRegrowth::Wool(6, true), 2);
			TestEq(*this, TEXT("12 fed"), WoolRegrowth::Wool(12, true), 2);
			TestEq(*this, TEXT("9 hungry"), WoolRegrowth::Wool(9, false), 1);
			TestEq(*this, TEXT("12 hungry"), WoolRegrowth::Wool(12, false), 1);
		});
	});
}

#endif
