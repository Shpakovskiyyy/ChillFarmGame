// Percent text: a fraction becomes a short "NN%" string.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "PercentText.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FPercentTextSpec, "ChillFarmGame.UI.PercentText", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FPercentTextSpec)

void FPercentTextSpec::Define()
{
	Describe("Format", [this]()
	{
		It("rounds to the nearest whole percent", [this]()
		{
			TestEq(*this, TEXT("0.256"), PercentText::Format(0.256f), FString(TEXT("26%")));
			TestEq(*this, TEXT("0.254"), PercentText::Format(0.254f), FString(TEXT("25%")));
			TestEq(*this, TEXT("0.5"), PercentText::Format(0.5f), FString(TEXT("50%")));
		});

		It("clamps to 0..100", [this]()
		{
			TestEq(*this, TEXT("0"), PercentText::Format(0.f), FString(TEXT("0%")));
			TestEq(*this, TEXT("1"), PercentText::Format(1.f), FString(TEXT("100%")));
			TestEq(*this, TEXT("above 1"), PercentText::Format(1.5f), FString(TEXT("100%")));
			TestEq(*this, TEXT("negative"), PercentText::Format(-0.2f), FString(TEXT("0%")));
		});

		It("rounds small and near-full fractions to the ends", [this]()
		{
			TestEq(*this, TEXT("0.004"), PercentText::Format(0.004f), FString(TEXT("0%")));
			TestEq(*this, TEXT("0.996"), PercentText::Format(0.996f), FString(TEXT("100%")));
		});
	});
}

#endif
