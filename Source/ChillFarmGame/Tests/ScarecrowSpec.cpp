// Which tiles the scarecrows keep birds off.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Scarecrow.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FScarecrowSpec, "ChillFarmGame.Farming.Scarecrow", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FScarecrowSpec)

void FScarecrowSpec::Define()
{
	Describe("IsCovered", [this]()
	{
		It("covers tiles within Radius of a scarecrow and nothing farther", [this]()
		{
			const TArray<FIntPoint> Scarecrows{ FIntPoint(0, 0) };
			const TConstArrayView<FIntPoint> View = Scarecrows;

			TestTrue(TEXT("(4, 0) is on the edge"), Scarecrow::IsCovered(FIntPoint(4, 0), View));
			TestTrue(TEXT("(2, 3) is inside (4 + 9 <= 16)"), Scarecrow::IsCovered(FIntPoint(2, 3), View));
			TestFalse(TEXT("(3, 3) is outside (9 + 9 > 16)"), Scarecrow::IsCovered(FIntPoint(3, 3), View));
			TestFalse(TEXT("(5, 0) is beyond the edge"), Scarecrow::IsCovered(FIntPoint(5, 0), View));
		});

		It("covers nothing when there are no scarecrows", [this]()
		{
			const TArray<FIntPoint> NoScarecrows{};
			const TConstArrayView<FIntPoint> View = NoScarecrows;

			TestFalse(TEXT("(0, 0) uncovered"), Scarecrow::IsCovered(FIntPoint(0, 0), View));
		});

		It("covers with any one of several scarecrows", [this]()
		{
			const TArray<FIntPoint> Scarecrows{ FIntPoint(10, 10), FIntPoint(0, 8) };
			const TConstArrayView<FIntPoint> View = Scarecrows;

			TestTrue(TEXT("(0, 4) is Radius from the second"), Scarecrow::IsCovered(FIntPoint(0, 4), View));
			TestFalse(TEXT("(0, 3) between the two is not covered"), Scarecrow::IsCovered(FIntPoint(0, 3), View));
		});
	});

	Describe("GetBirdChancePercent", [this]()
	{
		It("is 10 uncovered but not in winter or when covered", [this]()
		{
			TestEq(*this, TEXT("Spring, uncovered"), Scarecrow::GetBirdChancePercent(EFarmSeason::Spring, false), 10);
			TestEq(*this, TEXT("Spring, covered"), Scarecrow::GetBirdChancePercent(EFarmSeason::Spring, true), 0);
			TestEq(*this, TEXT("Winter, uncovered"), Scarecrow::GetBirdChancePercent(EFarmSeason::Winter, false), 0);
			TestEq(*this, TEXT("Winter, covered"), Scarecrow::GetBirdChancePercent(EFarmSeason::Winter, true), 0);
		});
	});
}

#endif
