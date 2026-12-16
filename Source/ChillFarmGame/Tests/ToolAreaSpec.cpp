// Which tiles an upgraded tool works.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "ToolArea.h"

using namespace TileTestUtils;

namespace ToolAreaSpecPrivate
{
	const FIntPoint TargetTile(10, 10);

	FIntPoint ToolFacing(int32 InX, int32 InY) { return FIntPoint(InX, InY); }

	// Points as "(10, 10),(11, 10)", so failures read like the expectation. Not called Describe:
	// the spec fixture has a Describe member that would hide a free function of that name.
	FString PointsToString(const TArray<FIntPoint>& InPoints)
	{
		FString Result;
		for (const FIntPoint& Point : InPoints)
		{
			if (!Result.IsEmpty()) Result += TEXT(",");
			Result += ToTestString(Point);
		}
		return Result;
	}
}

using namespace ToolAreaSpecPrivate;

BEGIN_DEFINE_SPEC(FToolAreaSpec, "ChillFarmGame.Farmer.ToolArea", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FToolAreaSpec)

void FToolAreaSpec::Define()
{
	Describe("Levels 1 and 2", [this]()
	{
		It("gives only the target at level 0, whatever the facing", [this]()
		{
			const FString Expected = TEXT("(10, 10)");
			for (const FIntPoint FacingDir : { ToolFacing(1, 0), ToolFacing(-1, 0), ToolFacing(0, 1), ToolFacing(0, -1), ToolFacing(1, 1) })
				TestEq(*this, TEXT("Level 0"), PointsToString(ToolArea::Get(TargetTile, FacingDir, 0)), Expected);
		});

		It("gives a line of 3 along the facing at level 1", [this]()
		{
			const FString ExpectedX = TEXT("(10, 10),(11, 10),(12, 10)");
			const FString ExpectedY = TEXT("(10, 10),(10, 11),(10, 12)");
			TestEq(*this, TEXT("Level 1, facing +X"), PointsToString(ToolArea::Get(TargetTile, ToolFacing(1, 0), 1)), ExpectedX);
			TestEq(*this, TEXT("Level 1, facing +Y"), PointsToString(ToolArea::Get(TargetTile, ToolFacing(0, 1), 1)), ExpectedY);
		});

		It("gives a line of 5 at level 2", [this]()
		{
			const TArray<FIntPoint> Tiles = ToolArea::Get(TargetTile, ToolFacing(1, 0), 2);
			const FString ExpectedLine = TEXT("(10, 10),(11, 10),(12, 10),(13, 10),(14, 10)");
			const FString ExpectedEnd = TEXT("(14, 10)");
			TestEq(*this, TEXT("Level 2 count"), PointsToString(Tiles), ExpectedLine);
			TestEq(*this, TEXT("Level 2 ends at (14, 10)"), ToTestString(Tiles.Last()), ExpectedEnd);
		});
	});

	Describe("Level 3", [this]()
	{
		It("gives nine tiles in three rows, ordered by row then across", [this]()
		{
			const TArray<FIntPoint> FacingPlusX = ToolArea::Get(TargetTile, ToolFacing(1, 0), 3);
			const FString ExpectedFirstThree = TEXT("(10, 9),(10, 10),(10, 11)");
			const FString ExpectedLast = TEXT("(12, 11)");
			TestEq(*this, TEXT("Level 3 count"), FacingPlusX.Num(), 9);
			TestEq(*this, TEXT("Level 3 first three"), PointsToString(TArray({ FacingPlusX[0], FacingPlusX[1], FacingPlusX[2] })), ExpectedFirstThree);
			TestEq(*this, TEXT("Level 3 last tile"), ToTestString(FacingPlusX.Last()), ExpectedLast);

			// Facing (0, 1): rows run along +Y, across is -X, so the first row reads (11, 10), (10, 10), (9, 10).
			const TArray<FIntPoint> FacingPlusY = ToolArea::Get(TargetTile, ToolFacing(0, 1), 3);
			const FString ExpectedFirstThreeY = TEXT("(11, 10),(10, 10),(9, 10)");
			TestEq(*this, TEXT("Level 3 count, facing +Y"), FacingPlusY.Num(), 9);
			TestEq(*this, TEXT("Level 3 first three, facing +Y"), PointsToString(TArray({ FacingPlusY[0], FacingPlusY[1], FacingPlusY[2] })), ExpectedFirstThreeY);
		});

		It("gives only the target for a facing that is not a unit axis direction", [this]()
		{
			const FString Expected = TEXT("(10, 10)");
			for (const int32 Level : { 0, 1, 2, 3 })
				TestEq(*this, TEXT("Diagonal facing, level ") + FString::FromInt(Level),
					PointsToString(ToolArea::Get(TargetTile, ToolFacing(1, 1), Level)), Expected);
			TestEq(*this, TEXT("Zero facing"), PointsToString(ToolArea::Get(TargetTile, ToolFacing(0, 0), 3)), Expected);
		});
	});

	Describe("Clamping", [this]()
	{
		It("treats any level outside 0..3 as 0 or 3", [this]()
		{
			const FString Single = TEXT("(10, 10)");
			TestEq(*this, TEXT("Level -5"), PointsToString(ToolArea::Get(TargetTile, ToolFacing(1, 0), -5)), Single);

			const FString Level3 = PointsToString(ToolArea::Get(TargetTile, ToolFacing(1, 0), 3));
			TestEq(*this, TEXT("Level 7"), PointsToString(ToolArea::Get(TargetTile, ToolFacing(1, 0), 7)), Level3);
		});
	});
}

#endif
