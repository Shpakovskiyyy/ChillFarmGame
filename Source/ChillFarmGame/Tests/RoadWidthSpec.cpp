// Which tiles a wide road covers.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "RoadWidth.h"

using namespace TileTestUtils;

namespace RoadWidthSpecPrivate
{
	constexpr int32 RoadGridSize = 10;
	// FIntPoint has no constexpr constructor, so this is a runtime constant.
	const FIntPoint RoadGrid(RoadGridSize, RoadGridSize);

	// Every covered tile as a readable "(X, Y)" list, sorted, so a test can compare the whole set.
	// Not named Describe: that would clash with the spec's own Describe member.
	FString AsSortedString(TSet<FIntPoint> InTiles)
	{
		TArray<FIntPoint> Tiles = InTiles.Array();
		// Sorted by Y then X, matching the "(5, 5), (6, 5), (5, 6), (6, 6)" style expectations.
		Tiles.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.Y != B.Y ? A.Y < B.Y : A.X < B.X; });

		FString Result;
		for (const FIntPoint& Tile : Tiles)
		{
			if (!Result.IsEmpty()) Result += TEXT(", ");
			Result += FString::Printf(TEXT("(%d, %d)"), Tile.X, Tile.Y);
		}
		return Result;
	}
}

using namespace RoadWidthSpecPrivate;

BEGIN_DEFINE_SPEC(FRoadWidthSpec, "ChillFarmGame.World.RoadWidth", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FRoadWidthSpec)

void FRoadWidthSpec::Define()
{
	Describe("Widen", [this]()
	{
		It("leaves a width 1 path as the path itself", [this]()
		{
			const auto Covered = RoadWidth::Widen({ FIntPoint(5, 5) }, 1, RoadGrid);
			TestEq(*this, TEXT("Width 1"), AsSortedString(Covered), FString(TEXT("(5, 5)")));
		});

		It("extends a width 2 path to +1 in X and Y", [this]()
		{
			const auto Covered = RoadWidth::Widen({ FIntPoint(5, 5) }, 2, RoadGrid);
			TestEq(*this, TEXT("Width 2"), AsSortedString(Covered), FString(TEXT("(5, 5), (6, 5), (5, 6), (6, 6)")));
		});

		It("makes a width 3 path a square around the tile", [this]()
		{
			const auto Covered = RoadWidth::Widen({ FIntPoint(5, 5) }, 3, RoadGrid);
			TestEq(*this, TEXT("Width 3"), Covered.Num(), 9);
			TestTrue(TEXT("Corner covered"), Covered.Contains(FIntPoint(4, 4)));
			TestTrue(TEXT("Far corner covered"), Covered.Contains(FIntPoint(6, 6)));
		});

		It("drops the part of a square that is outside the grid", [this]()
		{
			const auto Covered = RoadWidth::Widen({ FIntPoint(0, 0) }, 3, RoadGrid);
			TestEq(*this, TEXT("Grid corner"), AsSortedString(Covered), FString(TEXT("(0, 0), (1, 0), (0, 1), (1, 1)")));
		});

		It("merges overlapping squares of a path", [this]()
		{
			const auto Covered = RoadWidth::Widen({ FIntPoint(5, 5), FIntPoint(6, 5) }, 3, RoadGrid);
			TestEq(*this, TEXT("Two path tiles"), Covered.Num(), 12);
		});

		It("returns nothing for an empty path", [this]()
		{
			const auto Covered = RoadWidth::Widen(TConstArrayView<FIntPoint>(), 3, RoadGrid);
			TestEq(*this, TEXT("Empty path"), Covered.Num(), 0);
		});

		It("counts a width below 1 as 1 and above 3 as 3", [this]()
		{
			const auto Covered0 = RoadWidth::Widen({ FIntPoint(5, 5) }, 0, RoadGrid);
			const auto Covered1 = RoadWidth::Widen({ FIntPoint(5, 5) }, 1, RoadGrid);
			const auto Covered4 = RoadWidth::Widen({ FIntPoint(5, 5) }, 4, RoadGrid);
			const auto Covered3 = RoadWidth::Widen({ FIntPoint(5, 5) }, 3, RoadGrid);
			TestEq(*this, TEXT("Width 0 as 1"), AsSortedString(Covered0), AsSortedString(Covered1));
			TestEq(*this, TEXT("Width 4 as 3"), AsSortedString(Covered4), AsSortedString(Covered3));
		});
	});
}

#endif
