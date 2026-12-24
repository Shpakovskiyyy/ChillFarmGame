// Acceptance tests for the tiles the villages keep free of resources: the footprints, the row in
// front of every building but the well, and the ring around the well. Pure rule examples and the
// subsystem behaviour the rule drives, on a flat 64 x 64 grass map.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "VillageGround.h"
#include "VillageLayout.h"
#include "VillageSubsystem.h"
#include "ResourceType.h"
#include "ResourceSubsystem.h"
#include "TileWorldSubsystem.h"

using namespace TileTestUtils;

namespace VillageGroundAcceptanceSpecPrivate
{
	// Every example shares this map: flat grass, seed 1, one village at (16,16).
	inline constexpr int32 VGMapSize = 64;
	inline const FIntPoint VGSize(VGMapSize, VGMapSize);
	inline constexpr int32 VGSeed = 1;
	inline constexpr int32 VGCentre = 16;

	// A resource every tile from (4,4) to (28,28) holds, plus one at (40,40).
	inline constexpr int32 VGBlockLow = 4;
	inline constexpr int32 VGBlockHigh = 28;
	inline constexpr int32 VGFar = 40;

	// A building of one kind with a square footprint of InSide tiles, for the rule examples.
	FVillageBuilding MakeVGBuilding(EVillageBuildingKind InKind, const FIntPoint& InNW, int32 InSide, ETileDirection InFacing)
	{
		FVillageBuilding Building;
		Building.Kind = InKind;
		Building.NW = InNW;
		Building.Size = FIntPoint(InSide, InSide);
		Building.Facing = InFacing;
		return Building;
	}

	// A tree type that stands on grass, with room for one tile between resources.
	UResourceTypeData* MakeVGTreeType()
	{
		auto* Type = NewObject<UResourceTypeData>();
		Type->Id = TEXT("VillageGroundTree");
		Type->Density.Add(EBiomeType::Plains, 1.f);
		Type->MinSpacing = 1;
		Type->AllowedTiles = { ETileType::Grass };
		Type->MinWaterDistance = 1;
		Type->MinRoadDistance = 1;
		return Type;
	}

	FTileResource MakeVGTree(const FIntPoint& InTile, UResourceTypeData* InType)
	{
		FTileResource Resource;
		Resource.Tile = InTile;
		Resource.Type = InType;
		Resource.Seed = VGSeed;
		return Resource;
	}

	// A flat grass map: the type on every tile of an NxN layout.
	FTileGrid MakeVGFlatGrass(int32 Size)
	{
		FTileGrid Grid(MakeLayout(Size, Size));
		for (int32 Y = 0; Y < Size; ++Y)
		{
			for (int32 X = 0; X < Size; ++X)
			{
				Grid.ApplyMutation(FIntPoint(X, Y), FTileMutation()
					.SetType(ETileType::Grass)
					.SetBiome(EBiomeType::Plains));
			}
		}
		return Grid;
	}

	// A resource subsystem holding a tree on every tile of the block plus (40,40), wired the way
	// the generator does it.
	UResourceSubsystem* MakeVGResources(UTileWorldSubsystem& InTiles, UResourceTypeData* InTree)
	{
		TArray<FTileResource> Generated;
		for (int32 Y = VGBlockLow; Y <= VGBlockHigh; ++Y)
		{
			for (int32 X = VGBlockLow; X <= VGBlockHigh; ++X) Generated.Add(MakeVGTree(FIntPoint(X, Y), InTree));
		}
		Generated.Add(MakeVGTree(FIntPoint(VGFar, VGFar), InTree));

		auto* Resources = NewObject<UResourceSubsystem>();
		Resources->BindToTileWorld(InTiles);
		Resources->SetGeneratedResources(Generated);
		return Resources;
	}

	// The tiles kept clear of the buildings the layout rule gives for the test village: what the
	// subsystem test compares its cleared resources against.
	TSet<FIntPoint> MakeVGExpectedClear(const FTileGrid& InGrid)
	{
		const auto Buildings = VillageLayout::Build(InGrid, FIntPoint(VGCentre, VGCentre), VGSeed);
		return VillageGround::GetTiles(Buildings, InGrid.GetSize()).Union(VillageGround::GetDoorways(Buildings, InGrid.GetSize()));
	}

	// The block tiles that lost their resource to the village subsystem.
	TSet<FIntPoint> MakeVGClearedTiles(const UResourceSubsystem& InResources)
	{
		TSet<FIntPoint> Cleared;
		for (int32 Y = VGBlockLow; Y <= VGBlockHigh; ++Y)
		{
			for (int32 X = VGBlockLow; X <= VGBlockHigh; ++X)
			{
				const auto Tile = FIntPoint(X, Y);
				if (!InResources.HasResource(Tile)) Cleared.Add(Tile);
			}
		}
		return Cleared;
	}
}

BEGIN_DEFINE_SPEC(FVillageGroundAcceptanceSpec, "ChillFarmGame.WorldGeneration.VillageGround", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FVillageGroundAcceptanceSpec)

void FVillageGroundAcceptanceSpec::Define()
{
	using namespace VillageGroundAcceptanceSpecPrivate;

	Describe("The rule", [this]()
	{
		It("keeps the footprint and the south door row of a house", [this]()
		{
			const TArray<FVillageBuilding> Buildings = { MakeVGBuilding(EVillageBuildingKind::House, FIntPoint(10, 10), 3, ETileDirection::South) };
			const auto Tiles = VillageGround::GetTiles(Buildings, VGSize);

			TestEq(*this, TEXT("Tiles kept clear"), Tiles.Num(), 12);
			TestTrue(TEXT("The south front row is in"), Tiles.Contains(FIntPoint(10, 13)) && Tiles.Contains(FIntPoint(11, 13)) && Tiles.Contains(FIntPoint(12, 13)));
			TestFalse(TEXT("The west front row is out"), Tiles.Contains(FIntPoint(9, 13)));
			TestFalse(TEXT("The east front row is out"), Tiles.Contains(FIntPoint(13, 11)));
			TestFalse(TEXT("The north side is out"), Tiles.Contains(FIntPoint(11, 9)));
		});

		It("keeps the footprint and the north door row of a seed stall", [this]()
		{
			const TArray<FVillageBuilding> Buildings = { MakeVGBuilding(EVillageBuildingKind::SeedStall, FIntPoint(10, 10), 2, ETileDirection::North) };
			const auto Tiles = VillageGround::GetTiles(Buildings, VGSize);

			TestEq(*this, TEXT("Tiles kept clear"), Tiles.Num(), 6);
			TestTrue(TEXT("The north front row is in"), Tiles.Contains(FIntPoint(10, 9)) && Tiles.Contains(FIntPoint(11, 9)));
			TestFalse(TEXT("The south side is out"), Tiles.Contains(FIntPoint(10, 12)));
		});

		It("keeps the door row outside a building that faces east or west", [this]()
		{
			FVillageBuilding Building;
			Building.Kind = EVillageBuildingKind::Smithy;
			Building.NW = FIntPoint(10, 20);
			Building.Size = FIntPoint(3, 3);

			Building.Facing = ETileDirection::East;
			const auto East = VillageGround::GetTiles({ Building }, FIntPoint(64, 64));
			TestEq(*this, TEXT("Footprint and east row"), East.Num(), 12);
			for (int32 Y = 20; Y < 23; ++Y) TestTrue(TEXT("East row"), East.Contains(FIntPoint(13, Y)));

			Building.Facing = ETileDirection::West;
			const auto West = VillageGround::GetTiles({ Building }, FIntPoint(64, 64));
			TestEq(*this, TEXT("Footprint and west row"), West.Num(), 12);
			for (int32 Y = 20; Y < 23; ++Y) TestTrue(TEXT("West row"), West.Contains(FIntPoint(9, Y)));
		});

		It("keeps the ring around the well", [this]()
		{
			const TArray<FVillageBuilding> Buildings = { MakeVGBuilding(EVillageBuildingKind::Well, FIntPoint(16, 16), 1, ETileDirection::South) };
			const auto Tiles = VillageGround::GetTiles(Buildings, VGSize);

			TestEq(*this, TEXT("Tiles kept clear"), Tiles.Num(), 9);
			TestTrue(TEXT("The ring tile is in"), Tiles.Contains(FIntPoint(17, 17)));
			TestFalse(TEXT("Two tiles away is out"), Tiles.Contains(FIntPoint(18, 16)));
		});

		It("shares the ring tile with a noticeboard in front of the well", [this]()
		{
			const TArray<FVillageBuilding> Buildings = {
				MakeVGBuilding(EVillageBuildingKind::Well, FIntPoint(16, 16), 1, ETileDirection::South),
				MakeVGBuilding(EVillageBuildingKind::Noticeboard, FIntPoint(18, 16), 1, ETileDirection::West),
			};
			const auto Tiles = VillageGround::GetTiles(Buildings, VGSize);

			TestEq(*this, TEXT("Tiles kept clear"), Tiles.Num(), 10);
			TestTrue(TEXT("The front tile is the ring tile"), Tiles.Contains(FIntPoint(17, 16)));
		});

		It("leaves the tile between two houses out", [this]()
		{
			const TArray<FVillageBuilding> Buildings = {
				MakeVGBuilding(EVillageBuildingKind::House, FIntPoint(10, 10), 3, ETileDirection::South),
				MakeVGBuilding(EVillageBuildingKind::House, FIntPoint(14, 10), 3, ETileDirection::South),
			};
			const auto Tiles = VillageGround::GetTiles(Buildings, VGSize);

			TestEq(*this, TEXT("Tiles kept clear"), Tiles.Num(), 24);
			TestFalse(TEXT("The gap between them stays free ground"), Tiles.Contains(FIntPoint(13, 11)));
		});

		It("cuts the ring at the map corner", [this]()
		{
			const TArray<FVillageBuilding> Buildings = { MakeVGBuilding(EVillageBuildingKind::Well, FIntPoint(0, 0), 1, ETileDirection::South) };
			const auto Tiles = VillageGround::GetTiles(Buildings, VGSize);

			TestEq(*this, TEXT("Tiles kept clear"), Tiles.Num(), 4);
		});

		It("drops the front row that is off the map", [this]()
		{
			const TArray<FVillageBuilding> Buildings = { MakeVGBuilding(EVillageBuildingKind::House, FIntPoint(0, 10), 3, ETileDirection::West) };
			const auto Tiles = VillageGround::GetTiles(Buildings, VGSize);

			TestEq(*this, TEXT("Tiles kept clear"), Tiles.Num(), 9);
		});

		It("keeps nothing without buildings", [this]()
		{
			const TArray<FVillageBuilding> Buildings;
			TestEq(*this, TEXT("Tiles kept clear"), VillageGround::GetTiles(Buildings, VGSize).Num(), 0);
		});
	});

	Describe("The doorways", [this]()
	{
		It("are the door tile and the eight around it", [this]()
		{
			// The door of a 3 x 3 house at (10,10) facing south is (11,13).
			const TArray<FVillageBuilding> Buildings = { MakeVGBuilding(EVillageBuildingKind::House, FIntPoint(10, 10), 3, ETileDirection::South) };
			const auto Tiles = VillageGround::GetDoorways(Buildings, VGSize);

			TestEq(*this, TEXT("Tiles"), Tiles.Num(), 9);
			TestTrue(TEXT("A step out and to the side"), Tiles.Contains(FIntPoint(12, 14)));
			TestFalse(TEXT("Two steps out"), Tiles.Contains(FIntPoint(11, 15)));
		});

		It("leave the well out and stop at the map edge", [this]()
		{
			const TArray<FVillageBuilding> Buildings = {
				MakeVGBuilding(EVillageBuildingKind::Well, FIntPoint(30, 30), 1, ETileDirection::South),
				MakeVGBuilding(EVillageBuildingKind::House, FIntPoint(0, 10), 3, ETileDirection::West),
			};
			// The door is off the map at (-1,11), so only the column beside it is left.
			TestEq(*this, TEXT("Tiles"), VillageGround::GetDoorways(Buildings, VGSize).Num(), 3);
		});
	});

	Describe("The clearing", [this]()
	{
		It("reaches three tiles from a footprint on every side", [this]()
		{
			const auto Clearing = VillageGround::GetClearing({ MakeVGBuilding(EVillageBuildingKind::House, FIntPoint(20, 20), 3, ETileDirection::South) }, VGSize);
			TestEqual(TEXT("9x9 tiles"), Clearing.Num(), 81);
			TestTrue(TEXT("The north-west corner"), Clearing.Contains(FIntPoint(17, 17)));
			TestTrue(TEXT("The south-east corner"), Clearing.Contains(FIntPoint(25, 25)));
			TestFalse(TEXT("One further"), Clearing.Contains(FIntPoint(26, 25)));
		});

		It("stops at the map edge", [this]()
		{
			const auto Clearing = VillageGround::GetClearing({ MakeVGBuilding(EVillageBuildingKind::Well, FIntPoint(0, 0), 1, ETileDirection::South) }, VGSize);
			TestEqual(TEXT("4x4 tiles"), Clearing.Num(), 16);
		});
	});

	Describe("The subsystems", [this]()
	{
		It("leave no tree near a building, but keep bushes and trees further away", [this]()
		{
			const auto Count = [this](const TCHAR* InId, const TSet<FIntPoint>& InClearing)
			{
				auto* Type = MakeVGTreeType();
				Type->Id = InId;
				auto* Tiles = NewObject<UTileWorldSubsystem>();
				Tiles->SetGrid(MakeVGFlatGrass(VGMapSize));
				auto* Resources = MakeVGResources(*Tiles, Type);
				auto* Village = NewObject<UVillageSubsystem>();
				Village->BindToTileWorld(*Tiles);
				Village->BuildPlan(Tiles->GetGrid(), { FIntPoint(VGCentre, VGCentre) }, VGSeed);
				TestTrue(TEXT("(40,40) keeps its resource"), Resources->HasResource(FIntPoint(VGFar, VGFar)));
				int32 Left = 0;
				for (const auto& Tile : InClearing) if (Resources->HasResource(Tile)) ++Left;
				return Left;
			};

			const auto Buildings = VillageLayout::Build(MakeVGFlatGrass(VGMapSize), FIntPoint(VGCentre, VGCentre), VGSeed);
			const auto Clearing = VillageGround::GetClearing(Buildings, VGSize);
			TestEqual(TEXT("Oaks in the clearing"), Count(TEXT("Oak"), Clearing), 0);
			TestTrue(TEXT("Bushes in the clearing"), Count(TEXT("Bush"), Clearing) > 0);
		});

		It("clears the keep-clear tiles and refuses resources on them", [this]()
		{
			auto* Tree = MakeVGTreeType();
			const FIntPoint Board(18, 16);
			const FIntPoint Ring(17, 17);

			// The expected tiles come from a layout on a fresh map: VillageLayout::Build refuses
			// Occupied tiles, so it cannot run after BuildPlan has marked the footprints.
			const auto LayoutClear = MakeVGExpectedClear(MakeVGFlatGrass(VGMapSize));

			auto* Tiles = NewObject<UTileWorldSubsystem>();
			Tiles->SetGrid(MakeVGFlatGrass(VGMapSize));
			auto* Resources = MakeVGResources(*Tiles, Tree);

			auto* Village = NewObject<UVillageSubsystem>();
			Village->BindToTileWorld(*Tiles);
			Village->BuildPlan(Tiles->GetGrid(), { FIntPoint(VGCentre, VGCentre) }, VGSeed);

			TestFalse(TEXT("The noticeboard tile has no resource"), Resources->HasResource(Board));
			TestTrue(TEXT("The noticeboard tile is occupied"), Tiles->GetGrid().GetTile(Board).HasFlag(ETileFlags::Occupied));
			TestFalse(TEXT("The ring tile has no resource"), Resources->HasResource(Ring));
			TestFalse(TEXT("The ring tile is not occupied"), Tiles->GetGrid().GetTile(Ring).HasFlag(ETileFlags::Occupied));

			// The block lost its resource exactly on the tiles the layout rule keeps clear.
			const auto FindClear = MakeVGClearedTiles(*Resources);
			TSet<FIntPoint> LayoutClearInBlock;
			for (const auto& Tile : LayoutClear)
			{
				if (Tile.X >= VGBlockLow && Tile.X <= VGBlockHigh && Tile.Y >= VGBlockLow && Tile.Y <= VGBlockHigh)
				{
					LayoutClearInBlock.Add(Tile);
				}
			}
			TestTrue(TEXT("The block matches the cleared tiles"), FindClear.Num() == LayoutClearInBlock.Num() && FindClear.Includes(LayoutClearInBlock));
			TestTrue(TEXT("The block is not empty"), !FindClear.IsEmpty());

			TestTrue(TEXT("(40,40) keeps its resource"), Resources->HasResource(FIntPoint(VGFar, VGFar)));
			TestFalse(TEXT("A resource on the ring tile is refused"), Resources->CanAddResource(MakeVGTree(Ring, Tree)));
			TestTrue(TEXT("A resource beside the block is allowed"), Resources->CanAddResource(MakeVGTree(FIntPoint(VGFar + 1, VGFar), Tree)));

			// A new map of the same size starts with nothing kept clear.
			Tiles->ClearWorld();
			Tiles->SetGrid(MakeVGFlatGrass(VGMapSize));
			TestTrue(TEXT("The new map accepts a resource on the old ring tile"), Resources->CanAddResource(MakeVGTree(Ring, Tree)));
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
