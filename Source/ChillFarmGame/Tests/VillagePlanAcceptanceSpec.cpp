// Acceptance tests for the village plan: which villages a map of village centres yields, which
// buildings stand in each, and which resources have to be cleared from the footprints.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "VillageLayout.h"
#include "VillagePlan.h"
#include "VillageSubsystem.h"
#include "ResourceType.h"
#include "ResourceSubsystem.h"
#include "TileWorldSubsystem.h"

using namespace TileTestUtils;

namespace VillagePlanAcceptanceSpecPrivate
{
	// The map every example shares: flat grass, seed 1.
	inline constexpr int32 VPMapSize = 64;
	inline constexpr int32 VPSeed = 1;
	inline constexpr int32 VPFirstCentre = 16;
	inline constexpr int32 VPSecondCentre = 48;

	// A square flat grass map, every tile buildable ground.
	FTileGrid MakeFlatGrass(int32 Size)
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

	// The number of tiles the footprints cover, counted once per tile.
	int32 CountFootprintTiles(const TArray<FVillageBuilding>& InBuildings)
	{
		TSet<FIntPoint> Covered;
		for (const auto& Building : InBuildings)
		{
			for (int32 Y = Building.NW.Y; Y < Building.NW.Y + Building.Size.Y; ++Y)
			{
				for (int32 X = Building.NW.X; X < Building.NW.X + Building.Size.X; ++X)
				{
					Covered.Add(FIntPoint(X, Y));
				}
			}
		}
		return Covered.Num();
	}

	int32 CountVillageOccupied(const FTileGrid& InGrid)
	{
		int32 Count = 0;
		for (const auto& Tile : InGrid.GetTiles()) Count += Tile.HasFlag(ETileFlags::Occupied) ? 1 : 0;
		return Count;
	}

	// True when every tile of the footprint is buildable ground on the map: the buildings stand on
	// real grass, not on water or off the map.
	bool AllFootprintsOnGround(const FTileGrid& InGrid, const TArray<FVillageBuilding>& InBuildings)
	{
		for (const auto& Building : InBuildings)
		{
			for (int32 Y = Building.NW.Y; Y < Building.NW.Y + Building.Size.Y; ++Y)
			{
				for (int32 X = Building.NW.X; X < Building.NW.X + Building.Size.X; ++X)
				{
					const auto* Tile = InGrid.FindTile(FIntPoint(X, Y));
					if (!Tile || Tile->Type != ETileType::Grass) return false;
				}
			}
		}
		return true;
	}

	int32 CountVillageKind(const TArray<FVillageBuilding>& InBuildings, EVillageBuildingKind InKind)
	{
		int32 Count = 0;
		for (const auto& Building : InBuildings) if (Building.Kind == InKind) ++Count;
		return Count;
	}

	const FVillageBuilding* FindKindInVillage(const TArray<FVillageBuilding>& InBuildings, EVillageBuildingKind InKind)
	{
		for (const auto& Building : InBuildings) if (Building.Kind == InKind) return &Building;
		return nullptr;
	}

	// The buildings the layout rule gives for a centre, as the plan must give them.
	bool SameBuildings(const TArray<FVillageBuilding>& A, const TArray<FVillageBuilding>& B)
	{
		if (A.Num() != B.Num()) return false;
		for (int32 Index = 0; Index < A.Num(); ++Index)
		{
			if (A[Index].Kind != B[Index].Kind || A[Index].NW != B[Index].NW) return false;
			if (A[Index].Size != B[Index].Size || A[Index].Facing != B[Index].Facing) return false;
		}
		return true;
	}

	UResourceTypeData* MakeTreeType()
	{
		auto* Type = NewObject<UResourceTypeData>();
		Type->Id = TEXT("VillagePlanTree");
		Type->Density.Add(EBiomeType::Plains, 1.f);
		Type->MinSpacing = 1;
		Type->AllowedTiles = { ETileType::Grass };
		Type->MinWaterDistance = 1;
		Type->MinRoadDistance = 1;
		return Type;
	}

	FTileResource MakeTree(const FIntPoint& InTile, UResourceTypeData* InType)
	{
		FTileResource Resource;
		Resource.Tile = InTile;
		Resource.Type = InType;
		Resource.Seed = VPSeed;
		return Resource;
	}

	// A test world: a grass tile world with the tiles in InOccupied flagged, a resource subsystem
	// holding a tree on each of InResources, wired the way the generator does it.
	struct FVillageTestWorld
	{
		UTileWorldSubsystem* Tiles = nullptr;
		UResourceSubsystem* Resources = nullptr;
		UResourceTypeData* Tree = nullptr;
	};

	FVillageTestWorld MakeVillageTestWorld(TConstArrayView<FIntPoint> InOccupied, TConstArrayView<FIntPoint> InResources)
	{
		FVillageTestWorld World;
		World.Tree = MakeTreeType();
		auto Grid = MakeFlatGrass(VPMapSize);
		TArray<FTileResource> Generated;
		for (const auto& Tile : InOccupied)
		{
			Grid.ApplyMutation(Tile, FTileMutation().SetFlag(ETileFlags::Occupied, true));
		}
		for (const auto& Tile : InResources) Generated.Add(MakeTree(Tile, World.Tree));

		World.Tiles = NewObject<UTileWorldSubsystem>();
		World.Tiles->SetGrid(MoveTemp(Grid));
		World.Resources = NewObject<UResourceSubsystem>();
		World.Resources->BindToTileWorld(*World.Tiles);
		World.Resources->SetGeneratedResources(Generated);
		return World;
	}

	// The buildings the subsystem says stand on a tile, or "none".
	FString DescribeTile(const UVillageSubsystem& InSub, const FIntPoint& InTile)
	{
		const auto* Building = InSub.FindBuilding(InTile);
		return Building ? UEnum::GetValueAsString(Building->Kind) : TEXT("none");
	}
}

BEGIN_DEFINE_SPEC(FVillagePlanAcceptanceSpec, "ChillFarmGame.WorldGeneration.VillagePlan", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FVillagePlanAcceptanceSpec)

void FVillagePlanAcceptanceSpec::Define()
{
	using namespace VillagePlanAcceptanceSpecPrivate;

	Describe("The rule", [this]()
	{
		It("lays one village per distinct centre", [this]()
		{
			const auto Grid = MakeFlatGrass(VPMapSize);
			const TArray<FIntPoint> Centres = { FIntPoint(VPFirstCentre, VPFirstCentre), FIntPoint(VPSecondCentre, VPSecondCentre) };

			const auto Result = VillagePlan::Plan(Grid, Centres, VPSeed, {});
			TestEq(*this, TEXT("Villages"), Result.Villages.Num(), 2);
			if (Result.Villages.Num() != 2) return;

			TestEq(*this, TEXT("First centre"), Result.Villages[0].Centre, Centres[0]);
			TestEq(*this, TEXT("Second centre"), Result.Villages[1].Centre, Centres[1]);

			const auto FirstExpected = VillageLayout::Build(Grid, Centres[0], VPSeed);
			const auto SecondExpected = VillageLayout::Build(Grid, Centres[1], VPSeed + 1);
			TestTrue(TEXT("First village equals Build(seed 1)"), SameBuildings(Result.Villages[0].Buildings, FirstExpected));
			TestTrue(TEXT("Second village equals Build(seed 2)"), SameBuildings(Result.Villages[1].Buildings, SecondExpected));
			TestEq(*this, TEXT("Nothing to clear"), Result.ResourcesToClear.Num(), 0);
		});

		It("covers the footprints of every village", [this]()
		{
			const auto Grid = MakeFlatGrass(VPMapSize);
			const TArray<FIntPoint> Centres = { FIntPoint(VPFirstCentre, VPFirstCentre), FIntPoint(VPSecondCentre, VPSecondCentre) };

			const auto Result = VillagePlan::Plan(Grid, Centres, VPSeed, {});
			if (!TestEq(*this, TEXT("Village count"), Result.Villages.Num(), 2)) return;
			for (int32 Index = 0; Index < Result.Villages.Num(); ++Index)
			{
				const int32 Houses = CountVillageKind(Result.Villages[Index].Buildings, EVillageBuildingKind::House);
				const auto Label = FString::Printf(TEXT("village %d (%d houses)"), Index, Houses);
				TestTrue(FString::Printf(TEXT("%s: footprints on grass"), *Label), AllFootprintsOnGround(Grid, Result.Villages[Index].Buildings));
				const int32 Covered = CountFootprintTiles(Result.Villages[Index].Buildings);
				// Every shop at its full size.
				int32 Expected = 0;
				for (const auto& Building : Result.Villages[Index].Buildings)
				{
					Expected += Building.Size.X * Building.Size.Y;
					if (Building.Kind != EVillageBuildingKind::House) TestEq(*this, TEXT("Shop size"), Building.Size, VillageLayout::SizeOf(Building.Kind));
				}
				TestTrue(TEXT("Two or three houses"), Houses == 2 || Houses == 3);
				TestEq(*this, FString::Printf(TEXT("%s: tiles covered"), *Label), Covered, Expected);
			}
		});

		It("puts the noticeboard on an occupied resource tile and clears it", [this]()
		{
			auto Grid = MakeFlatGrass(VPMapSize);
			const FIntPoint Centre(VPFirstCentre, VPFirstCentre);
			const FIntPoint Board(VPFirstCentre + 2, VPFirstCentre);

			Grid.ApplyMutation(Board, FTileMutation().SetFlag(ETileFlags::Occupied, true));
			const TArray<FIntPoint> Occupied = { Board };
			const auto Result = VillagePlan::Plan(Grid, { Centre }, VPSeed, Occupied);
			TestEq(*this, TEXT("Villages"), Result.Villages.Num(), 1);
			if (Result.Villages.Num() != 1) return;

			const auto* Noticeboard = FindKindInVillage(Result.Villages[0].Buildings, EVillageBuildingKind::Noticeboard);
			TestTrue(TEXT("The noticeboard stands on the resource tile"), Noticeboard != nullptr);
			if (Noticeboard) TestEq(*this, TEXT("Noticeboard tile"), Noticeboard->NW, Board);
			TestTrue(TEXT("The resource is in the list to clear"), Result.ResourcesToClear.Contains(Board));
		});

		It("keeps every building in place when its footprint contains a resource", [this]()
		{
			auto Grid = MakeFlatGrass(VPMapSize);
			const FIntPoint Centre(VPFirstCentre, VPFirstCentre);
			const auto Expected = VillageLayout::Build(Grid, Centre, VPSeed);
			TArray<FIntPoint> Resources;
			for (const auto& Building : Expected)
			{
				if (Building.Size.X == 1) continue;
				const auto Tile = Building.GetMax();
				Grid.ApplyMutation(Tile, FTileMutation().SetFlag(ETileFlags::Occupied, true));
				Resources.Add(Tile);
			}

			TestTrue(TEXT("Shops and houses"), Resources.Num() >= 6);
			const auto Result = VillagePlan::Plan(Grid, { Centre }, VPSeed, Resources);
			if (!TestEq(*this, TEXT("Villages"), Result.Villages.Num(), 1)) return;
			TestTrue(TEXT("Same layout"), SameBuildings(Result.Villages[0].Buildings, Expected));
			TestEq(*this, TEXT("Resources to clear"), Result.ResourcesToClear.Num(), Resources.Num());
			for (const auto& Tile : Resources) TestTrue(TEXT("Under footprint"), Result.ResourcesToClear.Contains(Tile));
		});

		It("reserves earlier footprints even on resource tiles and counts skipped seeds", [this]()
		{
			auto Grid = MakeFlatGrass(VPMapSize);
			const FIntPoint First(16, 16);
			const FIntPoint Board(18, 16);
			const FIntPoint Last(48, 48);
			Grid.ApplyMutation(Board, FTileMutation().SetFlag(ETileFlags::Occupied, true));
			const auto Result = VillagePlan::Plan(Grid, { First, Board, Last }, VPSeed, { Board });
			if (!TestEq(*this, TEXT("Middle centre blocked"), Result.Villages.Num(), 2)) return;
			TestEq(*this, TEXT("Last centre"), Result.Villages[1].Centre, Last);
			const auto Expected = VillageLayout::Build(Grid, Last, VPSeed + 2);
			TestTrue(TEXT("Skipped centre counts"), SameBuildings(Result.Villages[1].Buildings, Expected));
		});

		It("still checks terrain when a resource can be cleared", [this]()
		{
			auto Grid = MakeFlatGrass(VPMapSize);
			const FIntPoint Centre(16, 16);
			const FIntPoint East(18, 16);
			Grid.ApplyMutation(East, FTileMutation().SetHeight(1).SetFlag(ETileFlags::Occupied, true));
			const auto Result = VillagePlan::Plan(Grid, { Centre }, VPSeed, { East });
			if (!TestEq(*this, TEXT("Villages"), Result.Villages.Num(), 1)) return;
			const auto& Buildings = Result.Villages[0].Buildings;
			const auto* Board = FindKindInVillage(Buildings, EVillageBuildingKind::Noticeboard);
			if (!TestTrue(TEXT("Noticeboard present"), Board != nullptr)) return;
			TestEq(*this, TEXT("West at well height"), Board->NW, FIntPoint(14, 16));
			TestEq(*this, TEXT("Higher resource stays"), Result.ResourcesToClear.Num(), 0);

			Grid.ApplyMutation(Centre, FTileMutation().SetType(ETileType::Water).SetFlag(ETileFlags::Occupied, true));
			const auto Wet = VillageLayout::Build(Grid, Centre, VPSeed, { Centre });
			TestEq(*this, TEXT("Water cannot hold the well"), Wet.Num(), 0);
		});

		It("moves the noticeboard west when the east tile is occupied", [this]()
		{
			auto Grid = MakeFlatGrass(VPMapSize);
			const FIntPoint Centre(VPFirstCentre, VPFirstCentre);
			Grid.ApplyMutation(FIntPoint(VPFirstCentre + 2, VPFirstCentre), FTileMutation().SetFlag(ETileFlags::Occupied, true));

			const auto Result = VillagePlan::Plan(Grid, { Centre }, VPSeed, {});
			TestEq(*this, TEXT("Villages"), Result.Villages.Num(), 1);
			if (Result.Villages.Num() != 1) return;

			const auto* Noticeboard = FindKindInVillage(Result.Villages[0].Buildings, EVillageBuildingKind::Noticeboard);
			TestTrue(TEXT("The noticeboard is there"), Noticeboard != nullptr);
			if (Noticeboard)
			{
				TestEq(*this, TEXT("Noticeboard tile"), Noticeboard->NW, FIntPoint(VPFirstCentre - 2, VPFirstCentre));
				TestEq(*this, TEXT("Noticeboard faces the well"), Noticeboard->Facing, ETileDirection::East);
			}
			TestEq(*this, TEXT("Nothing to clear"), Result.ResourcesToClear.Num(), 0);
		});

		It("puts the noticeboard on another tile around the well when its four spots are occupied", [this]()
		{
			auto Grid = MakeFlatGrass(VPMapSize);
			const FIntPoint Centre(VPFirstCentre, VPFirstCentre);
			const TArray<FIntPoint> Spots = {
				FIntPoint(VPFirstCentre + 2, VPFirstCentre),
				FIntPoint(VPFirstCentre - 2, VPFirstCentre),
				FIntPoint(VPFirstCentre, VPFirstCentre + 2),
				FIntPoint(VPFirstCentre, VPFirstCentre - 2),
			};
			for (const auto& Spot : Spots)
			{
				Grid.ApplyMutation(Spot, FTileMutation().SetFlag(ETileFlags::Occupied, true));
			}

			const auto Result = VillagePlan::Plan(Grid, { Centre }, VPSeed, {});
			TestEq(*this, TEXT("Villages"), Result.Villages.Num(), 1);
			if (Result.Villages.Num() != 1) return;
			const auto* Noticeboard = Result.Villages[0].Buildings.FindByPredicate([](const FVillageBuilding& Building) { return Building.Kind == EVillageBuildingKind::Noticeboard; });
			TestTrue(TEXT("The noticeboard is there"), Noticeboard != nullptr);
			if (Noticeboard)
			{
				const auto Offset = Noticeboard->NW - Centre;
				TestFalse(TEXT("On a free tile"), Spots.Contains(Noticeboard->NW));
				TestEq(*this, TEXT("As near as the others"), FMath::Max(FMath::Abs(Offset.X), FMath::Abs(Offset.Y)), VillageLayout::NoticeboardOffset);
			}

			// The village is not empty: the well stands on the centre and the shops were placed.
			TestEq(*this, TEXT("The well is there"), CountVillageKind(Result.Villages[0].Buildings, EVillageBuildingKind::Well), 1);
			TestEq(*this, TEXT("The general store is there"), CountVillageKind(Result.Villages[0].Buildings, EVillageBuildingKind::GeneralStore), 1);
			TestEq(*this, TEXT("The smithy is there"), CountVillageKind(Result.Villages[0].Buildings, EVillageBuildingKind::Smithy), 1);
			TestTrue(TEXT("The houses are there"), CountVillageKind(Result.Villages[0].Buildings, EVillageBuildingKind::House) >= 2);
			TestTrue(TEXT("Footprints on grass"), AllFootprintsOnGround(Grid, Result.Villages[0].Buildings));
		});

		It("leaves a resource far from every village alone", [this]()
		{
			auto Grid = MakeFlatGrass(VPMapSize);
			const auto Centre = FIntPoint(VPFirstCentre, VPFirstCentre);
			const FIntPoint Far(VPSecondCentre - 8, VPFirstCentre);
			Grid.ApplyMutation(Far, FTileMutation().SetFlag(ETileFlags::Occupied, true));

			const auto Result = VillagePlan::Plan(Grid, { Centre }, VPSeed, { Far });
			TestEq(*this, TEXT("Villages"), Result.Villages.Num(), 1);
			TestEq(*this, TEXT("Nothing to clear"), Result.ResourcesToClear.Num(), 0);
			TestFalse(TEXT("The far resource is not listed"), Result.ResourcesToClear.Contains(Far));
		});

		It("lays one village when the centre is given twice", [this]()
		{
			const auto Grid = MakeFlatGrass(VPMapSize);
			const auto Centre = FIntPoint(VPFirstCentre, VPFirstCentre);

			const auto Result = VillagePlan::Plan(Grid, { Centre, Centre }, VPSeed, {});
			TestEq(*this, TEXT("Villages"), Result.Villages.Num(), 1);
			if (Result.Villages.Num() != 1) return;
			TestTrue(TEXT("Footprints on grass"), AllFootprintsOnGround(Grid, Result.Villages[0].Buildings));
			TestEq(*this, TEXT("Nothing to clear"), Result.ResourcesToClear.Num(), 0);
		});

		It("lays nothing on an all-water map", [this]()
		{
			FTileGrid Grid(MakeLayout(VPMapSize, VPMapSize));
			for (int32 Y = 0; Y < VPMapSize; ++Y)
			{
				for (int32 X = 0; X < VPMapSize; ++X)
				{
					Grid.ApplyMutation(FIntPoint(X, Y), FTileMutation()
						.SetType(ETileType::Water)
						.SetBiome(EBiomeType::Water));
				}
			}
			const FIntPoint Centre(VPSecondCentre, VPSecondCentre);

			const auto Result = VillagePlan::Plan(Grid, { Centre }, VPSeed, {});
			TestEq(*this, TEXT("Villages"), Result.Villages.Num(), 0);
			TestEq(*this, TEXT("Nothing to clear"), Result.ResourcesToClear.Num(), 0);
		});
	});

	Describe("UVillageSubsystem", [this]()
	{
		It("clears the resources under the footprints and marks the tiles Occupied", [this]()
		{
			const FIntPoint Board(VPFirstCentre + 2, VPFirstCentre);
			auto World = MakeVillageTestWorld({ Board }, { Board });

			auto* Village = NewObject<UVillageSubsystem>();
			Village->BindToTileWorld(*World.Tiles);
			Village->BuildPlan(World.Tiles->GetGrid(), { FIntPoint(VPFirstCentre, VPFirstCentre) }, VPSeed);

			TestFalse(TEXT("The resource is gone"), World.Resources->HasResource(Board));
			TestTrue(TEXT("The tile is occupied"), World.Tiles->GetGrid().GetTile(Board).HasFlag(ETileFlags::Occupied));
			TestEq(*this, TEXT("The noticeboard is on the tile"), DescribeTile(*Village, Board), UEnum::GetValueAsString(EVillageBuildingKind::Noticeboard));

			const int32 Occupied = CountVillageOccupied(World.Tiles->GetGrid());
			TestEq(*this, TEXT("Exactly the footprint tiles are occupied"), Occupied, CountFootprintTiles(Village->GetVillages()[0].Buildings));

			TestEq(*this, TEXT("The well is on the centre"), DescribeTile(*Village, FIntPoint(VPFirstCentre, VPFirstCentre)), UEnum::GetValueAsString(EVillageBuildingKind::Well));
			TestEq(*this, TEXT("No building at (40,40)"), DescribeTile(*Village, FIntPoint(40, 40)), FString(TEXT("none")));
		});

		It("forgets everything when the world is cleared", [this]()
		{
			auto World = MakeVillageTestWorld({}, {});

			auto* Village = NewObject<UVillageSubsystem>();
			Village->BindToTileWorld(*World.Tiles);
			Village->BuildPlan(World.Tiles->GetGrid(), { FIntPoint(VPFirstCentre, VPFirstCentre) }, VPSeed);
			TestEq(*this, TEXT("The well is on the centre"), DescribeTile(*Village, FIntPoint(VPFirstCentre, VPFirstCentre)), UEnum::GetValueAsString(EVillageBuildingKind::Well));

			World.Tiles->ClearWorld();
			TestEq(*this, TEXT("No building after the world was cleared"), DescribeTile(*Village, FIntPoint(VPFirstCentre, VPFirstCentre)), FString(TEXT("none")));
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
