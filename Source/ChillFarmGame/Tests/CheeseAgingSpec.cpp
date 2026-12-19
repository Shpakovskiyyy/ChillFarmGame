// How good a wheel of cheese has become by age.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "CheeseAging.h"

using namespace TileTestUtils;

namespace CheeseAgingSpecPrivate
{
	// Rows of {days aged, expected grade} from the design. Written once, read by every test.
	constexpr int32 GradeTable[][2] = { {-1, 0}, {0, 0}, {6, 0}, {7, 1}, {13, 1}, {14, 2}, {27, 2}, {28, 3}, {100, 3} };
}

using namespace CheeseAgingSpecPrivate;

BEGIN_DEFINE_SPEC(FCheeseAgingSpec, "ChillFarmGame.Farming.CheeseAging", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FCheeseAgingSpec)

void FCheeseAgingSpec::Define()
{
	Describe("Grade", [this]()
	{
		It("gives the grade of every listed age", [this]()
		{
			for (const auto& Row : GradeTable)
			{
				TestEq(*this, FString::Printf(TEXT("%d days aged"), Row[0]), CheeseAging::Grade(Row[0]), Row[1]);
			}
		});

		It("treats a negative age as no days aged", [this]()
		{
			TestEq(*this, TEXT("-1 day"), CheeseAging::Grade(-1), 0);
			TestEq(*this, TEXT("a long negative age"), CheeseAging::Grade(-1000), 0);
		});

		It("stops at the top grade, however old the cheese", [this]()
		{
			TestEq(*this, TEXT("last day of the second grade"), CheeseAging::Grade(27), 2);
			TestEq(*this, TEXT("first day of the top grade"), CheeseAging::Grade(28), 3);
			TestEq(*this, TEXT("very old"), CheeseAging::Grade(1000), 3);
		});
	});
}

#endif
