// Village sites picked from scored candidates, kept far apart.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "VillageSites.h"

using namespace TileTestUtils;

namespace VillageSitesSpecPrivate
{
	TArray<VillageSites::FVillageCandidate> MakeExampleCandidates()
	{
		// The example set every spacing and count test shares.
		return {
			{ FIntPoint(0, 0), 5.f },
			{ FIntPoint(3, 0), 9.f },
			{ FIntPoint(10, 0), 4.f },
			{ FIntPoint(20, 0), 0.f },
		};
	}

	// Points as "(x, y)" joined with " ", readable in test failures.
	FString DescribePoints(const TArray<FIntPoint>& InPoints)
	{
		FString Result;
		for (const auto& Point : InPoints)
		{
			if (!Result.IsEmpty()) Result += TEXT(" ");
			Result += ToTestString(Point);
		}
		return Result;
	}
}

using namespace VillageSitesSpecPrivate;

BEGIN_DEFINE_SPEC(FVillageSitesSpec, "ChillFarmGame.World.VillageSites", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FVillageSitesSpec)

void FVillageSitesSpec::Define()
{
	Describe("Pick", [this]()
	{
		It("takes the highest scores and skips candidates closer than the spacing", [this]()
		{
			const auto Candidates = MakeExampleCandidates();
			const auto WithSpacing = VillageSites::Pick(Candidates, 3, 5);
			TestEq(*this, TEXT("Spacing 5"), DescribePoints(WithSpacing), DescribePoints({ FIntPoint(3, 0), FIntPoint(10, 0) }));

			const auto WithoutSpacing = VillageSites::Pick(Candidates, 3, 0);
			TestEq(*this, TEXT("Spacing 0"), DescribePoints(WithoutSpacing), DescribePoints({ FIntPoint(3, 0), FIntPoint(0, 0), FIntPoint(10, 0) }));
		});

		It("stops at the count and never picks a candidate with a score of 0 or less", [this]()
		{
			const auto Candidates = MakeExampleCandidates();
			TestEq(*this, TEXT("Count 1"), DescribePoints(VillageSites::Pick(Candidates, 1, 5)), DescribePoints({ FIntPoint(3, 0) }));
			TestEq(*this, TEXT("Count 0"), DescribePoints(VillageSites::Pick(Candidates, 0, 5)), DescribePoints({}));
			TestEq(*this, TEXT("Count more than the positive scores"), DescribePoints(VillageSites::Pick(Candidates, 10, 0)), DescribePoints({ FIntPoint(3, 0), FIntPoint(0, 0), FIntPoint(10, 0) }));
		});

		It("keeps a spacing that just fits and drops what it does not", [this]()
		{
			const auto Candidates = MakeExampleCandidates();
			TestEq(*this, TEXT("Spacing 7"), DescribePoints(VillageSites::Pick(Candidates, 3, 7)), DescribePoints({ FIntPoint(3, 0), FIntPoint(10, 0) }));
			TestEq(*this, TEXT("Spacing 8"), DescribePoints(VillageSites::Pick(Candidates, 3, 8)), DescribePoints({ FIntPoint(3, 0) }));
		});

		It("breaks score ties by smaller Y, then smaller X", [this]()
		{
			const TArray<VillageSites::FVillageCandidate> Candidates = {
				{ FIntPoint(5, 5), 2.f },
				{ FIntPoint(1, 1), 2.f },
				{ FIntPoint(9, 1), 2.f },
				{ FIntPoint(1, 0), 2.f },
			};
			TestEq(*this, TEXT("Ties"), DescribePoints(VillageSites::Pick(Candidates, 4, 0)), DescribePoints({ FIntPoint(1, 0), FIntPoint(1, 1), FIntPoint(9, 1), FIntPoint(5, 5) }));
		});

		It("gives an empty list for no candidates or none worth picking", [this]()
		{
			TestEq(*this, TEXT("No candidates"), DescribePoints(VillageSites::Pick({}, 3, 5)), DescribePoints({}));

			const TArray<VillageSites::FVillageCandidate> Candidates = { { FIntPoint(0, 0), 0.f }, { FIntPoint(4, 4), -1.f } };
			TestEq(*this, TEXT("No positive scores"), DescribePoints(VillageSites::Pick(Candidates, 3, 0)), DescribePoints({}));
		});

		It("measures distance between any two sites, not neighbours only", [this]()
		{
			// The spacing keeps sites apart by at least that many tiles: (0, 0) is exactly 5 from
			// (5, 0), which spacing 5 allows, so all three are picked, best score first.
			const TArray<VillageSites::FVillageCandidate> Candidates = {
				{ FIntPoint(0, 0), 1.f },
				{ FIntPoint(5, 0), 9.f },
				{ FIntPoint(20, 0), 5.f },
			};
			TestEq(*this, TEXT("All three"), DescribePoints(VillageSites::Pick(Candidates, 3, 5)), DescribePoints({ FIntPoint(5, 0), FIntPoint(20, 0), FIntPoint(0, 0) }));
		});
	});
}

#endif
