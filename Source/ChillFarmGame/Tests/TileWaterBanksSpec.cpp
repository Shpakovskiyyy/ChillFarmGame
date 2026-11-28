// Specs for the water's distance to its banks, the field the water material draws foam and depth from.
// Pure grid math, no world needed.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "TileWaterBanks.h"

using namespace TileTestUtils;

namespace TileWaterBanksSpecPrivate
{
	FTileWaterBankField ComputeAll(const FTileGrid& InGrid, float InMaxDistance = 4.f)
	{
		return FTileWaterBankField::Compute(InGrid, FIntPoint::ZeroValue, InGrid.GetSize(), InMaxDistance);
	}

	bool TestNear(FAutomationTestBase& Test, const FString& What, float Actual, float Expected)
	{
		if (FMath::IsNearlyEqual(Actual, Expected, 1.e-4f)) return true;
		Test.AddError(FString::Printf(TEXT("%s: Expected %.4f, got %.4f"), *What, Expected, Actual));
		return false;
	}
}

using namespace TileWaterBanksSpecPrivate;


BEGIN_DEFINE_SPEC(FTileWaterBanksSpec, "ChillFarmGame.TileWorld.WaterBanks", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FTileWaterBanksSpec)

void FTileWaterBanksSpec::Define()
{
	Describe("IsBankCorner", [this]()
	{
		It("is true for every corner of a land tile and false for corners among water only", [this]()
		{
			const FTileGrid Grid = MakeGrid({ TEXT("WWW"), TEXT("WGW"), TEXT("WWW") });
			for (const FIntPoint& Corner : { FIntPoint(1, 1), FIntPoint(2, 1), FIntPoint(1, 2), FIntPoint(2, 2) })
			{
				TestTrue(*FString::Printf(TEXT("Corner %s of the land tile"), *ToTestString(Corner)), FTileWaterBankField::IsBankCorner(Grid, Corner));
			}
			TestFalse(TEXT("Corner (0, 0)"), FTileWaterBankField::IsBankCorner(Grid, FIntPoint(0, 0)));
			TestFalse(TEXT("Corner (3, 1)"), FTileWaterBankField::IsBankCorner(Grid, FIntPoint(3, 1)));
		});

		It("treats the tiles beyond the map edge as water", [this]()
		{
			const FTileGrid Grid = MakeGrid({ TEXT("WW"), TEXT("WW") });
			for (int32 Y = 0; Y <= 2; ++Y)
			{
				for (int32 X = 0; X <= 2; ++X)
				{
					TestFalse(*FString::Printf(TEXT("Corner (%d, %d)"), X, Y), FTileWaterBankField::IsBankCorner(Grid, FIntPoint(X, Y)));
				}
			}
		});
	});

	Describe("Compute", [this]()
	{
		It("counts tiles away from a straight bank, capped at the maximum", [this]()
		{
			const FTileGrid Grid = MakeGrid({ TEXT("GWWWWWWW"), TEXT("GWWWWWWW"), TEXT("GWWWWWWW") });
			const FTileWaterBankField Field = ComputeAll(Grid, 4.f);

			// Corners 0 and 1 touch the land column; from there one tile per corner, up to 4.
			const float Expected[] = { 0.f, 0.f, 1.f, 2.f, 3.f, 4.f, 4.f, 4.f, 4.f };
			for (int32 X = 0; X <= 8; ++X)
			{
				TestNear(*this, FString::Printf(TEXT("Corner (%d, 1)"), X), Field.GetCornerDistance(FIntPoint(X, 1)), Expected[X]);
			}
		});

		It("measures across tiles diagonally", [this]()
		{
			const FTileGrid Grid = MakeGrid({ TEXT("GWWWW"), TEXT("WWWWW"), TEXT("WWWWW"), TEXT("WWWWW"), TEXT("WWWWW") });
			const FTileWaterBankField Field = ComputeAll(Grid, 4.f);

			TestNear(*this, TEXT("Corner (2, 2), one diagonal from the land tile's corner"), Field.GetCornerDistance(FIntPoint(2, 2)), UE_SQRT_2);
			TestNear(*this, TEXT("Corner (3, 1), two along"), Field.GetCornerDistance(FIntPoint(3, 1)), 2.f);
			TestNear(*this, TEXT("Corner (3, 2), one diagonal and one along"), Field.GetCornerDistance(FIntPoint(3, 2)), 1.f + UE_SQRT_2);
		});

		It("gives open water with no bank in reach the maximum everywhere", [this]()
		{
			const FTileGrid Grid = MakeGrid({ TEXT("WWW"), TEXT("WWW"), TEXT("WWW") });
			const FTileWaterBankField Field = ComputeAll(Grid, 3.f);
			TestNear(*this, TEXT("Corner (0, 0)"), Field.GetCornerDistance(FIntPoint(0, 0)), 3.f);
			TestNear(*this, TEXT("Corner (2, 1)"), Field.GetCornerDistance(FIntPoint(2, 1)), 3.f);
		});

		It("agrees with the whole map on both sides of a chunk border", [this]()
		{
			// Banks on both sides of the border, reachable only by reading past it.
			const FTileGrid Grid = MakeGrid({
				TEXT("GWWWWWWWWWWG"),
				TEXT("WWWWWWWWWWWW"),
				TEXT("WWWWWGWWWWWW"),
				TEXT("WWWWWWWWWWWW"),
				TEXT("GWWWWWWWWWWW"),
			});
			const FTileWaterBankField Whole = ComputeAll(Grid, 4.f);
			const FTileWaterBankField Left = FTileWaterBankField::Compute(Grid, FIntPoint(0, 0), FIntPoint(6, 5), 4.f);
			const FTileWaterBankField Right = FTileWaterBankField::Compute(Grid, FIntPoint(6, 0), FIntPoint(12, 5), 4.f);

			for (int32 Y = 0; Y <= 5; ++Y)
			{
				const FIntPoint Corner(6, Y);
				const float Expected = Whole.GetCornerDistance(Corner);
				TestNear(*this, FString::Printf(TEXT("Left chunk, corner (6, %d)"), Y), Left.GetCornerDistance(Corner), Expected);
				TestNear(*this, FString::Printf(TEXT("Right chunk, corner (6, %d)"), Y), Right.GetCornerDistance(Corner), Expected);
			}
			for (int32 X = 0; X <= 12; ++X)
			{
				const FTileWaterBankField& Part = X <= 6 ? Left : Right;
				TestNear(*this, FString::Printf(TEXT("Corner (%d, 3)"), X), Part.GetCornerDistance(FIntPoint(X, 3)), Whole.GetCornerDistance(FIntPoint(X, 3)));
			}
		});
	});

	Describe("MakeCustomData", [this]()
	{
		It("lists the four corners, the tile's world minimum corner and size, then its land neighbours", [this]()
		{
			// GWWW / WWWW on a layout moved away from the world origin.
			FTileGrid Grid(MakeLayout(4, 2, FVector(1000.0, -500.0, 0.0)));
			for (int32 Y = 0; Y < 2; ++Y)
			{
				for (int32 X = 0; X < 4; ++X)
				{
					const ETileType Type = (X == 0 && Y == 0) ? ETileType::Grass : ETileType::Water;
					Grid.ApplyMutation(FIntPoint(X, Y), FTileMutation().SetType(Type));
				}
			}

			const FTileWaterBankField Field = ComputeAll(Grid, 4.f);
			float Data[FTileWaterBankField::NumCustomDataFloats];
			Field.MakeCustomData(Grid, FIntPoint(2, 1), Data);

			TestNear(*this, TEXT("Corner (2, 1)"), Data[0], 1.f);
			TestNear(*this, TEXT("Corner (3, 1)"), Data[1], 2.f);
			TestNear(*this, TEXT("Corner (2, 2)"), Data[2], UE_SQRT_2);
			TestNear(*this, TEXT("Corner (3, 2)"), Data[3], 1.f + UE_SQRT_2);
			TestNear(*this, TEXT("Tile minimum X"), Data[4], 1200.f);
			TestNear(*this, TEXT("Tile minimum Y"), Data[5], -400.f);
			TestNear(*this, TEXT("Tile size"), Data[6], 100.f);
			TestNear(*this, TEXT("Land neighbours: none"), Data[7], 0.f);

			Field.MakeCustomData(Grid, FIntPoint(1, 1), Data);
			TestNear(*this, TEXT("Land neighbours of (1, 1): the grass at (0, 0), bit 0"), Data[7], 1.f);
		});
	});

	Describe("GetLandNeighborMask", [this]()
	{
		It("marks both banks of a river one tile wide", [this]()
		{
			const FTileGrid Grid = MakeGrid({ TEXT("GWG"), TEXT("GWG"), TEXT("GWG") });
			// Left column is bits 0, 3, 5; right column bits 2, 4, 7.
			const uint8 BothBanks = (1 << 0) | (1 << 3) | (1 << 5) | (1 << 2) | (1 << 4) | (1 << 7);
			TestEq(*this, TEXT("Mask of the river's middle tile"), FTileWaterBankField::GetLandNeighborMask(Grid, FIntPoint(1, 1)), BothBanks);
		});

		It("treats the tiles beyond the map edge as water", [this]()
		{
			const FTileGrid Grid = MakeGrid({ TEXT("WW"), TEXT("WG") });
			TestEq(*this, TEXT("Mask of (0, 0): only the grass at (1, 1), bit 7"), FTileWaterBankField::GetLandNeighborMask(Grid, FIntPoint(0, 0)), static_cast<uint8>(1 << 7));
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
