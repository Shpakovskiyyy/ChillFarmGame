// How villagers walk: the way over the tiles, the steps along it, and when they set out.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "VillageWalk.h"

using namespace TileTestUtils;

namespace VillageWalkSpecPrivate
{
	inline constexpr int32 WalkMapSize = 24;

	// Changes every tile of a rectangle, both corners included.
	void SetWalkTiles(FTileGrid& InOutGrid, const FIntPoint& InFirst, const FIntPoint& InLast, const FTileMutation& InMutation)
	{
		for (int32 Y = InFirst.Y; Y <= InLast.Y; ++Y)
		{
			for (int32 X = InFirst.X; X <= InLast.X; ++X) InOutGrid.ApplyMutation(FIntPoint(X, Y), InMutation);
		}
	}

	FTileGrid MakeWalkMap()
	{
		FTileGrid Grid(MakeLayout(WalkMapSize, WalkMapSize));
		SetWalkTiles(Grid, FIntPoint(0, 0), FIntPoint(WalkMapSize - 1, WalkMapSize - 1),
			FTileMutation().SetType(ETileType::Grass).SetBiome(EBiomeType::Plains));
		return Grid;
	}

	FTileMutation MakeOccupied() { return FTileMutation().SetFlag(ETileFlags::Occupied, true); }

	void CheckRoute(FAutomationTestBase& Test, const FVillageRoute& InRoute, const TArray<FIntPoint>& InTiles)
	{
		Test.TestTrue(TEXT("a way is found"), InRoute.bFound);
		if (!TestEq(Test, TEXT("steps"), InRoute.Tiles.Num(), InTiles.Num())) return;
		for (int32 Index = 0; Index < InTiles.Num(); ++Index)
		{
			TestEq(Test, FString::Printf(TEXT("step %d"), Index), InRoute.Tiles[Index], InTiles[Index]);
		}
	}
}

BEGIN_DEFINE_SPEC(FVillageWalkSpec, "ChillFarmGame.WorldGeneration.VillageWalk", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FVillageWalkSpec)

void FVillageWalkSpec::Define()
{
	using namespace VillageWalkSpecPrivate;

	Describe("The way", [this]()
	{
		It("goes straight and diagonally over open ground", [this]()
		{
			const auto Grid = MakeWalkMap();
			CheckRoute(*this, VillageWalk::FindRoute(Grid, FIntPoint(2, 2), FIntPoint(5, 2)), { FIntPoint(3, 2), FIntPoint(4, 2), FIntPoint(5, 2) });
			CheckRoute(*this, VillageWalk::FindRoute(Grid, FIntPoint(2, 2), FIntPoint(5, 5)), { FIntPoint(3, 3), FIntPoint(4, 4), FIntPoint(5, 5) });
			CheckRoute(*this, VillageWalk::FindRoute(Grid, FIntPoint(2, 2), FIntPoint(2, 2)), {});
		});

		It("cuts no corner", [this]()
		{
			auto Grid = MakeWalkMap();
			Grid.ApplyMutation(FIntPoint(3, 2), MakeOccupied());
			CheckRoute(*this, VillageWalk::FindRoute(Grid, FIntPoint(2, 2), FIntPoint(3, 3)), { FIntPoint(2, 3), FIntPoint(3, 3) });
		});

		It("leads around a building", [this]()
		{
			auto Grid = MakeWalkMap();
			SetWalkTiles(Grid, FIntPoint(10, 10), FIntPoint(12, 12), MakeOccupied());
			const auto Route = VillageWalk::FindRoute(Grid, FIntPoint(9, 11), FIntPoint(13, 11));
			TestTrue(TEXT("a way is found"), Route.bFound);
			for (const auto& Tile : Route.Tiles) TestTrue(TEXT("over a free tile"), VillageWalk::IsFree(Grid, Tile));
		});

		It("may start and end on something, but not cross it", [this]()
		{
			auto Grid = MakeWalkMap();
			Grid.ApplyMutation(FIntPoint(2, 2), MakeOccupied());
			Grid.ApplyMutation(FIntPoint(4, 2), MakeOccupied());
			CheckRoute(*this, VillageWalk::FindRoute(Grid, FIntPoint(2, 2), FIntPoint(4, 2)), { FIntPoint(3, 2), FIntPoint(4, 2) });

			SetWalkTiles(Grid, FIntPoint(10, 0), FIntPoint(10, WalkMapSize - 1), MakeOccupied());
			TestFalse(TEXT("through a wall"), VillageWalk::FindRoute(Grid, FIntPoint(5, 5), FIntPoint(15, 5)).bFound);
		});

		It("goes a long way around a stream, as far as the search reaches", [this]()
		{
			// The stream ends 40 tiles below the two banks.
			FTileGrid Grid(MakeLayout(WalkMapSize, WalkMapSize * 2));
			SetWalkTiles(Grid, FIntPoint(0, 0), FIntPoint(WalkMapSize - 1, WalkMapSize * 2 - 1), FTileMutation().SetType(ETileType::Grass).SetBiome(EBiomeType::Plains));
			SetWalkTiles(Grid, FIntPoint(10, 0), FIntPoint(10, 41), FTileMutation().SetType(ETileType::Water));
			TestTrue(TEXT("around the stream"), VillageWalk::FindRoute(Grid, FIntPoint(9, 2), FIntPoint(11, 2)).bFound);
			TestFalse(TEXT("with a short search"), VillageWalk::FindRoute(Grid, FIntPoint(9, 2), FIntPoint(11, 2), 16).bFound);
		});

		It("does not lead over water, up a cliff or off the map", [this]()
		{
			auto Water = MakeWalkMap();
			SetWalkTiles(Water, FIntPoint(10, 0), FIntPoint(10, WalkMapSize - 1), FTileMutation().SetType(ETileType::Water));
			TestFalse(TEXT("over water"), VillageWalk::FindRoute(Water, FIntPoint(5, 5), FIntPoint(15, 5)).bFound);

			auto Cliff = MakeWalkMap();
			SetWalkTiles(Cliff, FIntPoint(10, 0), FIntPoint(WalkMapSize - 1, WalkMapSize - 1), FTileMutation().SetHeight(1));
			TestFalse(TEXT("up a cliff"), VillageWalk::FindRoute(Cliff, FIntPoint(5, 5), FIntPoint(15, 5)).bFound);

			TestFalse(TEXT("off the map"), VillageWalk::FindRoute(MakeWalkMap(), FIntPoint(5, 5), FIntPoint(-1, 5)).bFound);
		});

		It("takes a road beside it and goes around a field", [this]()
		{
			auto Road = MakeWalkMap();
			SetWalkTiles(Road, FIntPoint(2, 3), FIntPoint(12, 3), FTileMutation().SetType(ETileType::Road));
			TestTrue(TEXT("on the road"), VillageWalk::FindRoute(Road, FIntPoint(2, 2), FIntPoint(12, 2)).Tiles.Contains(FIntPoint(7, 3)));

			auto Field = MakeWalkMap();
			SetWalkTiles(Field, FIntPoint(5, 4), FIntPoint(5, 6), FTileMutation().SetType(ETileType::Farmland));
			const auto Route = VillageWalk::FindRoute(Field, FIntPoint(3, 5), FIntPoint(7, 5));
			TestTrue(TEXT("a way is found"), Route.bFound);
			for (const auto& Tile : Route.Tiles) TestTrue(TEXT("beside the field"), Field.GetTile(Tile).Type != ETileType::Farmland);
		});
	});

	Describe("A walker", [this]()
	{
		It("follows the points and stops at the last", [this]()
		{
			FVillagerWalk Walk;
			Walk.Place(FVector2D(0.0, 0.0));
			Walk.Start({ FVector2D(100.0, 0.0), FVector2D(100.0, 100.0) });
			Walk.Advance(1.f, 50.f);
			TestTrue(TEXT("halfway to the corner"), Walk.GetLocation().Equals(FVector2D(50.0, 0.0), 0.01));
			Walk.Advance(1.f, 100.f);
			TestTrue(TEXT("around the corner"), Walk.GetLocation().Equals(FVector2D(100.0, 50.0), 0.01));
			TestTrue(TEXT("heading along the second part"), Walk.GetHeading().Equals(FVector2D(0.0, 1.0), 0.01));
			Walk.Advance(1.f, 100.f);
			TestTrue(TEXT("at the end"), Walk.GetLocation().Equals(FVector2D(100.0, 100.0), 0.01));
			TestFalse(TEXT("still walking"), Walk.IsWalking());
		});

		It("sets out after its delay", [this]()
		{
			FVillagerWalk Walk;
			Walk.Place(FVector2D(0.0, 0.0));
			Walk.Start({ FVector2D(100.0, 0.0) }, 2.f);
			Walk.Advance(1.f, 100.f);
			TestTrue(TEXT("waiting"), Walk.IsWaiting());
			Walk.Advance(1.5f, 100.f);
			TestTrue(TEXT("half a second on the way"), Walk.GetLocation().Equals(FVector2D(50.0, 0.0), 0.01));
		});

		It("stops for the farmer, but not forever", [this]()
		{
			const FVector2D Farmer(60.0, 0.0);
			FVillagerWalk Walk;
			Walk.Place(FVector2D(0.0, 0.0));
			Walk.Start({ FVector2D(10000.0, 0.0) });
			for (float Seconds = 0.f; Seconds < VillageWalk::PatienceSeconds; Seconds += 1.f) Walk.Advance(1.f, 10.f, Farmer);
			TestTrue(TEXT("met"), Walk.IsMeeting());
			TestTrue(TEXT("has not moved"), Walk.GetLocation().IsNearlyZero());

			Walk.Advance(1.f, 10.f, Farmer);
			TestFalse(TEXT("met after the patience is gone"), Walk.IsMeeting());
			TestTrue(TEXT("walks on"), Walk.GetLocation().X > 0.0);

			Walk.Advance(1.f, 10.f, FVector2D(5000.0, 0.0));
			Walk.Advance(1.f, 10.f, Farmer);
			TestTrue(TEXT("met again once the farmer has been away"), Walk.IsMeeting());
		});
	});

	Describe("The clock", [this]()
	{
		It("sends them to work early, but never by more than the limit", [this]()
		{
			const FIntPoint Home(0, 0);
			// 10 tiles with the detour are 1400 cm: 10 seconds, a third of an hour that lasts 30.
			TestTrue(TEXT("ten tiles"), FMath::IsNearlyEqual(VillageWalk::GetLeadHours(Home, FIntPoint(10, 0), 100.f, 140.f, 0.f, 30.f), 1.f / 3.f, 0.001f));
			TestTrue(TEXT("a long way"), VillageWalk::GetLeadHours(Home, FIntPoint(100, 0), 100.f, 140.f, 0.f, 30.f) == VillageWalk::MaxLeadHours);
			TestTrue(TEXT("a stopped clock"), VillageWalk::GetLeadHours(Home, FIntPoint(10, 0), 100.f, 140.f, 0.f, 0.f) == 0.f);
		});

		It("is told from a clock that was set", [this]()
		{
			constexpr float Elapsed = 0.02f;
			TestFalse(TEXT("running on"), VillageWalk::IsClockJump(2, 8.f, 2, 8.02f, Elapsed));
			TestTrue(TEXT("set forward"), VillageWalk::IsClockJump(2, 8.f, 2, 8.5f, Elapsed));
			TestTrue(TEXT("set back"), VillageWalk::IsClockJump(2, 8.f, 2, 7.9f, Elapsed));
			TestTrue(TEXT("another day"), VillageWalk::IsClockJump(2, 8.f, 3, 8.02f, Elapsed));
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
