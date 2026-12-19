// Which crops the birds visit: the same every time, about one in ten, none under a scarecrow or in winter.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Birds.h"
#include "FarmCalendar.h"
#include "StormDamage.h"

using namespace TileTestUtils;

namespace BirdsSpecPrivate
{
	TArray<FIntPoint> MakeField(int32 InSize)
	{
		TArray<FIntPoint> Tiles;
		for (int32 Y = 0; Y < InSize; ++Y) for (int32 X = 0; X < InSize; ++X) Tiles.Add(FIntPoint(X, Y));
		return Tiles;
	}
}


BEGIN_DEFINE_SPEC(FBirdsSpec, "ChillFarmGame.Farming.Birds", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FBirdsSpec)

void FBirdsSpec::Define()
{
	using namespace BirdsSpecPrivate;

	It("visits about one crop in ten, and the same ones every time", [this]()
	{
		const auto Field = MakeField(100);
		const auto Visited = Birds::GetVisited(7, 3, Field, {});
		TestTrue(FString::Printf(TEXT("About 1000 of 10000, got %d"), Visited.Num()), Visited.Num() > 850 && Visited.Num() < 1150);

		const auto Again = Birds::GetVisited(7, 3, Field, {});
		TestTrue(TEXT("The same tiles"), Again.Num() == Visited.Num() && Again.Includes(Visited));
		TestFalse(TEXT("Other tiles the next night"), Birds::GetVisited(7, 4, Field, {}).Includes(Visited));
	});

	It("rolls differently for swapped coordinates and for storms", [this]()
	{
		constexpr int32 Chance = 10;
		int32 Swapped = 0, Storm = 0, Visits = 0;
		for (const auto& Tile : MakeField(60))
		{
			if (Tile.X == Tile.Y || !Birds::IsVisited(1, 1, Tile, Chance)) continue;
			++Visits;
			if (Birds::IsVisited(1, 1, FIntPoint(Tile.Y, Tile.X), Chance)) ++Swapped;
			if (StormDamage::IsHit(1, 1, Tile, Chance)) ++Storm;
		}
		TestTrue(TEXT("Some visits"), Visits > 200);
		TestTrue(TEXT("Swapping is another roll"), Swapped < Visits / 2);
		TestTrue(TEXT("A storm is another roll"), Storm < Visits / 2);
	});

	It("stays away from scarecrows, and from every field in winter", [this]()
	{
		const auto Field = MakeField(20);
		const FIntPoint Scarecrow(10, 10);
		for (const auto& Tile : Birds::GetVisited(5, 2, Field, MakeArrayView(&Scarecrow, 1)))
		{
			const auto Offset = Tile - Scarecrow;
			TestTrue(FString::Printf(TEXT("(%d, %d) is out of the scarecrow's reach"), Tile.X, Tile.Y), Offset.X * Offset.X + Offset.Y * Offset.Y > 16);
		}

		constexpr int32 WinterDay = 3 * FarmCalendar::DaysPerSeason + 1;
		TestEq(*this, TEXT("Winter"), Birds::GetVisited(5, WinterDay, Field, {}).Num(), 0);
	});

	It("clamps the chance", [this]()
	{
		TestTrue(TEXT("Always"), Birds::IsVisited(1, 1, FIntPoint(3, 7), 150));
		TestFalse(TEXT("Never"), Birds::IsVisited(1, 1, FIntPoint(3, 7), -5));
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
