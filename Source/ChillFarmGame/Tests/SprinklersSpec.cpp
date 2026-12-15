// Which tiles a sprinkler waters.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Sprinklers.h"

using namespace TileTestUtils;

namespace SprinklersSpecPrivate
{
	FString TilesToString(const TArray<FIntPoint>& InTiles)
	{
		FString Result;
		for (const auto& Tile : InTiles)
		{
			if (!Result.IsEmpty()) Result += TEXT(", ");
			Result += FString::Printf(TEXT("(%d, %d)"), Tile.X, Tile.Y);
		}
		return Result;
	}
}

using namespace SprinklersSpecPrivate;

BEGIN_DEFINE_SPEC(FSprinklersSpec, "ChillFarmGame.Farming.Sprinklers", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FSprinklersSpec)

void FSprinklersSpec::Define()
{
	Describe("GetCovered", [this]()
	{
		It("tier 1 waters the 4 orthogonal neighbours, sorted by Y then X", [this]()
		{
			const auto Covered = Sprinklers::GetCovered(FIntPoint(2, 2), 1, FIntPoint(5, 5));
			TestEq(*this, TEXT("Covered"), TilesToString(Covered), FString(TEXT("(2, 1), (1, 2), (3, 2), (2, 3)")));
		});

		It("tier 2 waters the 8 around the centre", [this]()
		{
			const auto Covered = Sprinklers::GetCovered(FIntPoint(2, 2), 2, FIntPoint(5, 5));
			TestEq(*this, TEXT("Count"), Covered.Num(), 8);
			TestEq(*this, TEXT("Covered"), TilesToString(Covered),
				FString(TEXT("(1, 1), (2, 1), (3, 1), (1, 2), (3, 2), (1, 3), (2, 3), (3, 3)")));
		});

		It("tier 3 waters the 5x5 square without its own tile", [this]()
		{
			const auto Covered = Sprinklers::GetCovered(FIntPoint(2, 2), 3, FIntPoint(5, 5));
			TestEq(*this, TEXT("Count"), Covered.Num(), 24);
		});

		It("leaves out tiles outside the grid at the corner", [this]()
		{
			TestEq(*this, TEXT("Tier 1"), Sprinklers::GetCovered(FIntPoint(0, 0), 1, FIntPoint(5, 5)).Num(), 2);
			TestEq(*this, TEXT("Tier 2"), Sprinklers::GetCovered(FIntPoint(0, 0), 2, FIntPoint(5, 5)).Num(), 3);
			TestEq(*this, TEXT("Tier 3"), Sprinklers::GetCovered(FIntPoint(0, 0), 3, FIntPoint(5, 5)).Num(), 8);
			TestEq(*this, TEXT("Tier 1 tiles"), TilesToString(Sprinklers::GetCovered(FIntPoint(0, 0), 1, FIntPoint(5, 5))),
				FString(TEXT("(1, 0), (0, 1)")));
		});

		It("covers nothing for any other tier", [this]()
		{
			for (const int32 Tier : { -1, 0, 4, 99 })
			{
				TestEq(*this, FString::Printf(TEXT("Tier %d"), Tier), Sprinklers::GetCovered(FIntPoint(2, 2), Tier, FIntPoint(5, 5)).Num(), 0);
			}
		});
	});
}

#endif
