// Which crop tiles catch pests from infested neighbours overnight.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "PestSpread.h"

using namespace TileTestUtils;

namespace PestSpreadSpecPrivate
{
	// A row of InCount crops with the same name, starting at X = 0.
	TMap<FIntPoint, FName> PestRow(const TCHAR* InCropName, int32 InCount, int32 InY = 0)
	{
		TMap<FIntPoint, FName> Row;
		for (int32 X = 0; X < InCount; ++X)
		{
			Row.Add(FIntPoint(X, InY), FName(InCropName));
		}
		return Row;
	}

	// The set's tiles sorted by row then column, as readable text for failures.
	FString PestText(const TSet<FIntPoint>& InSet)
	{
		TArray<FIntPoint> Points = InSet.Array();
		Points.Sort([](const FIntPoint& A, const FIntPoint& B)
		{
			return A.Y != B.Y ? A.Y < B.Y : A.X < B.X;
		});
		FString Result;
		for (const FIntPoint& Point : Points)
		{
			if (!Result.IsEmpty()) Result += TEXT(", ");
			Result += FString::Printf(TEXT("(%d, %d)"), Point.X, Point.Y);
		}
		return Result.IsEmpty() ? TEXT("(empty)") : Result;
	}

	// TSet has no operator==, so compare by size and membership.
	bool PestSame(const TSet<FIntPoint>& A, const TSet<FIntPoint>& B)
	{
		if (A.Num() != B.Num()) return false;
		for (const FIntPoint& Point : A)
		{
			if (!B.Contains(Point)) return false;
		}
		return true;
	}
}

using namespace PestSpreadSpecPrivate;

BEGIN_DEFINE_SPEC(FPestSpreadSpec, "ChillFarmGame.Crops.Pests", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FPestSpreadSpec)

void FPestSpreadSpec::Define()
{
	Describe("Spread", [this]()
	{
		It("walks along a row one tile per night at 100 percent", [this]()
		{
			const TMap<FIntPoint, FName> Row = PestRow(TEXT("Corn"), 5);
			const TSet<FIntPoint> First = { FIntPoint(0, 0) };

			const TSet<FIntPoint> AfterNight1 = PestSpread::Spread(Row, First, 7, 12, 100);
			TestEq(*this, TEXT("One night"), PestText(AfterNight1), FString::Printf(TEXT("(%d, %d), (%d, %d)"), 0, 0, 1, 0));

			const TSet<FIntPoint> AfterNight2 = PestSpread::Spread(Row, AfterNight1, 7, 12, 100);
			TestEq(*this, TEXT("Two nights"), PestText(AfterNight2), FString::Printf(TEXT("(%d, %d), (%d, %d), (%d, %d)"), 0, 0, 1, 0, 2, 0));
		});

		It("keeps only the first tile at 0 percent", [this]()
		{
			const TMap<FIntPoint, FName> Row = PestRow(TEXT("Corn"), 5);
			const TSet<FIntPoint> First = { FIntPoint(0, 0) };
			const TSet<FIntPoint> AfterNight = PestSpread::Spread(Row, First, 7, 12, 0);
			TestEq(*this, TEXT("No spread"), PestText(AfterNight), FString::Printf(TEXT("(%d, %d)"), 0, 0));
		});

		It("never infects a different crop", [this]()
		{
			TMap<FIntPoint, FName> Row = PestRow(TEXT("Corn"), 2);
			Row.Add(FIntPoint(2, 0), FName(TEXT("Beans")));
			const TSet<FIntPoint> First = { FIntPoint(0, 0) };
			const TSet<FIntPoint> AfterNight = PestSpread::Spread(Row, First, 7, 12, 100);
			TestEq(*this, TEXT("Beans stay clean"), PestText(AfterNight), FString::Printf(TEXT("(%d, %d), (%d, %d)"), 0, 0, 1, 0));
		});

		It("never infects a diagonal tile", [this]()
		{
			TMap<FIntPoint, FName> Row = PestRow(TEXT("Corn"), 1);
			Row.Add(FIntPoint(1, 1), FName(TEXT("Corn")));
			const TSet<FIntPoint> First = { FIntPoint(0, 0) };
			const TSet<FIntPoint> AfterNight = PestSpread::Spread(Row, First, 7, 12, 100);
			TestEq(*this, TEXT("Only the infested tile"), PestText(AfterNight), FString::Printf(TEXT("(%d, %d)"), 0, 0));
		});

		It("drops an infested tile whose crop is gone", [this]()
		{
			const TMap<FIntPoint, FName> Row = PestRow(TEXT("Corn"), 2);
			const TSet<FIntPoint> First = { FIntPoint(0, 0), FIntPoint(9, 9) };
			const TSet<FIntPoint> AfterNight = PestSpread::Spread(Row, First, 7, 12, 100);
			TestEq(*this, TEXT("Hollow tile removed"), PestText(AfterNight), FString::Printf(TEXT("(%d, %d), (%d, %d)"), 0, 0, 1, 0));
		});

		It("gives the same result for the same arguments", [this]()
		{
			const TMap<FIntPoint, FName> Row = PestRow(TEXT("Corn"), 20);
			const TSet<FIntPoint> First = { FIntPoint(0, 0), FIntPoint(10, 0), FIntPoint(19, 0) };

			const TSet<FIntPoint> Once = PestSpread::Spread(Row, First, 7, 12, PestSpread::SpreadChancePercent);
			const TSet<FIntPoint> Twice = PestSpread::Spread(Row, First, 7, 12, PestSpread::SpreadChancePercent);
			TestEq(*this, TEXT("Same result"), PestText(Twice), PestText(Once));
		});

		It("rolls per tile, so other days and seeds give different sets", [this]()
		{
			const TMap<FIntPoint, FName> Row = PestRow(TEXT("Corn"), 40);
			TSet<FIntPoint> First;
			for (int32 X = 0; X < 40; X += 4) First.Add(FIntPoint(X, 0));

			const TSet<FIntPoint> Tonight = PestSpread::Spread(Row, First, 7, 12, 50);
			TestTrue(TEXT("Not empty at 50 percent"), !Tonight.IsEmpty());
			TestTrue(TEXT("Not everything at 50 percent"), Tonight.Num() < Row.Num());
			TestFalse(TEXT("Another day differs"), PestSame(Tonight, PestSpread::Spread(Row, First, 7, 13, 50)));
			TestFalse(TEXT("Another seed differs"), PestSame(Tonight, PestSpread::Spread(Row, First, 8, 12, 50)));
		});
	});
}

#endif
