// Acceptance tests for the village layout rule: which buildings stand on the village tiles, where
// they are, how big they are and which way they face.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "VillageLayout.h"

using namespace TileTestUtils;

namespace VillageLayoutSpecPrivate
{
	// The map the layout examples share: flat grass, village centre in the middle.
	inline constexpr int32 FlatMapSize = 48;
	inline constexpr int32 FlatCentre = 24;
	inline constexpr int32 FlatSeed = 1;

	// Seeds 1 to 20 on the flat map.
	inline constexpr int32 SeedFirst = 1;
	inline constexpr int32 SeedLast = 20;
	inline constexpr int32 OtherSeed = 7;

	// The well is the only building that faces a fixed way, not towards itself.
	inline constexpr ETileDirection WellFacing = ETileDirection::South;

	inline constexpr int32 SmallMapSize = 16;

	// Road ring map: grass, with a ring of road at Chebyshev distance 6 from the centre.
	inline constexpr int32 RingMapSize = 32;
	inline constexpr int32 RingCentre = 16;
	inline constexpr int32 RingRadius = 6;

	// Island map: a square of grass around the centre, water everywhere else.
	inline constexpr int32 IslandMapSize = 16;
	inline constexpr int32 IslandCentre = 8;
	inline constexpr int32 IslandSide = 5;

	inline constexpr int32 WellSide = 1;
	inline constexpr int32 NoticeboardSide = 1;
	inline constexpr int32 NoticeboardOffset = 2;   // centre + (2, 0)
	inline constexpr int32 HouseMin = 2;
	inline constexpr int32 HouseMax = 3;

	// A square map filled with one tile character.
	FTileGrid MakeSquareMap(int32 Size, TCHAR InChar)
	{
		FTileGrid Grid(MakeLayout(Size, Size));
		for (int32 Y = 0; Y < Size; ++Y)
		{
			for (int32 X = 0; X < Size; ++X)
			{
				const ETileType Type = CharToType(InChar);
				Grid.ApplyMutation(FIntPoint(X, Y), FTileMutation()
					.SetType(Type)
					.SetBiome(Type == ETileType::Water ? EBiomeType::Water : EBiomeType::Plains));
			}
		}
		return Grid;
	}

	// A square grass map with a ring of road tiles at exactly Chebyshev distance Radius around
	// the centre. The ring is walkable ground that is not buildable, like a real road.
	FTileGrid MakeRoadRingMap(int32 Size, int32 Centre, int32 Radius)
	{
		auto Grid = MakeSquareMap(Size, TEXT('G'));
		for (int32 Y = 0; Y < Size; ++Y)
		{
			for (int32 X = 0; X < Size; ++X)
			{
				const int32 Distance = FMath::Max(FMath::Abs(X - Centre), FMath::Abs(Y - Centre));
				if (Distance == Radius) Grid.ApplyMutation(FIntPoint(X, Y), FTileMutation().SetType(ETileType::Road));
			}
		}
		return Grid;
	}

	// An island of grass of Side tiles around the centre, water everywhere else.
	FTileGrid MakeIslandMap(int32 Size, int32 Centre, int32 Side)
	{
		auto Grid = MakeSquareMap(Size, TEXT('W'));
		const int32 Half = Side / 2;
		for (int32 Y = Centre - Half; Y <= Centre + Half; ++Y)
		{
			for (int32 X = Centre - Half; X <= Centre + Half; ++X)
			{
				Grid.ApplyMutation(FIntPoint(X, Y), FTileMutation().SetType(ETileType::Grass));
			}
		}
		return Grid;
	}

	int32 CountKind(const TArray<FVillageBuilding>& InBuildings, EVillageBuildingKind InKind)
	{
		int32 Count = 0;
		for (const auto& Building : InBuildings) if (Building.Kind == InKind) ++Count;
		return Count;
	}

	const FVillageBuilding* FindKind(const TArray<FVillageBuilding>& InBuildings, EVillageBuildingKind InKind)
	{
		for (const auto& Building : InBuildings) if (Building.Kind == InKind) return &Building;
		return nullptr;
	}

	// A building footprint as "Kind(x0,y0)", readable in test failures.
	FString DescribeBuildings(const TArray<FVillageBuilding>& InBuildings)
	{
		FString Result;
		for (const auto& Building : InBuildings)
		{
			if (!Result.IsEmpty()) Result += TEXT(" ");
			Result += FString::Printf(TEXT("%s%s"), *UEnum::GetValueAsString(Building.Kind), *ToTestString(Building.NW));
		}
		return Result;
	}

	// The facing the rule asks for: the direction from a building's centre towards the well. The well
	// stands on the centre tile itself, so this rule is only about the other buildings.
	ETileDirection FacingTowards(const FIntPoint& InBuildingCentre, const FIntPoint& InWell)
	{
		const auto Offset = InWell - InBuildingCentre;
		if (FMath::Abs(Offset.X) >= FMath::Abs(Offset.Y)) return Offset.X > 0 ? ETileDirection::East : ETileDirection::West;
		return Offset.Y > 0 ? ETileDirection::South : ETileDirection::North;
	}

	// How far apart two footprints are, in the worst case: 0 when they share a tile, 1 when they
	// touch (even diagonally), 2 or more when a whole tile is empty between them.
	int32 FootprintGap(const FVillageBuilding& A, const FVillageBuilding& B)
	{
		const int32 X = FMath::Max(FMath::Max(A.NW.X - (B.NW.X + B.Size.X), B.NW.X - (A.NW.X + A.Size.X)), 0);
		const int32 Y = FMath::Max(FMath::Max(A.NW.Y - (B.NW.Y + B.Size.Y), B.NW.Y - (A.NW.Y + A.Size.Y)), 0);
		return FMath::Max(X, Y);
	}

	// Every rule the layout must keep, checked for one result: each footprint stands on buildable
	// ground, no two footprints share a tile, every building but the Well and the Noticeboard is
	// Chebyshev MinPlacementDistance to MaxPlacementDistance tiles from the village centre, and each
	// faces the well.
	void CheckLayoutRules(FAutomationTestBase& Test, const FTileGrid& InGrid, const FIntPoint& InCentre,
		const TArray<FVillageBuilding>& InBuildings, const FString& InLabel, uint8 InCentreHeight)
	{
		for (const auto& Building : InBuildings)
		{
			const FString Where = FString::Printf(TEXT("%s: %s %s"), *InLabel, *UEnum::GetValueAsString(Building.Kind), *ToTestString(Building.NW));

			for (int32 Y = Building.NW.Y; Y < Building.NW.Y + Building.Size.Y; ++Y)
			{
				for (int32 X = Building.NW.X; X < Building.NW.X + Building.Size.X; ++X)
				{
					const auto* Tile = InGrid.FindTile(FIntPoint(X, Y));
					Test.TestTrue(FString::Printf(TEXT("%s: tile (%d,%d) inside the map"), *Where, X, Y), Tile != nullptr);
					if (!Tile) continue;
					Test.TestTrue(FString::Printf(TEXT("%s: tile (%d,%d) is buildable ground"), *Where, X, Y),
						Tile->Type == ETileType::Grass || Tile->Type == ETileType::Dirt || Tile->Type == ETileType::Sand);
					TestEq(Test, FString::Printf(TEXT("%s: tile is flat"), *Where), Tile->Slope, static_cast<uint8>(0));
					TestEq(Test, FString::Printf(TEXT("%s: tile height matches the centre"), *Where), Tile->Height, InCentreHeight);
					Test.TestFalse(FString::Printf(TEXT("%s: tile is not occupied"), *Where), Tile->HasFlag(ETileFlags::Occupied));
				}
			}

			const auto CentreTile = Building.NW + Building.Size / 2;
			if (Building.Kind == EVillageBuildingKind::Well)
			{
				TestEq(Test, TEXT("%s: the well stands on the centre"), Building.NW, InCentre);
			}
			else if (Building.Kind != EVillageBuildingKind::Noticeboard)
			{
				// Every tile of the footprint, not only its centre, must be in the band around the well.
				int32 Nearest = TNumericLimits<int32>::Max();
				int32 Farthest = TNumericLimits<int32>::Min();
				for (int32 Y = Building.NW.Y; Y < Building.NW.Y + Building.Size.Y; ++Y)
				{
					for (int32 X = Building.NW.X; X < Building.NW.X + Building.Size.X; ++X)
					{
						const int32 Distance = FMath::Max(FMath::Abs(X - InCentre.X), FMath::Abs(Y - InCentre.Y));
						Nearest = FMath::Min(Nearest, Distance);
						Farthest = FMath::Max(Farthest, Distance);
					}
				}
				Test.TestTrue(FString::Printf(TEXT("%s: tiles %d..%d tiles from the centre"), *Where, Nearest, Farthest),
					Nearest >= VillageLayout::MinPlacementDistance && Farthest <= VillageLayout::MaxPlacementDistance);
			}
			// The facing rule is about the direction towards the well; the well has no direction to
			// face towards and so faces South by the rule.
			const ETileDirection ExpectedFacing = Building.Kind == EVillageBuildingKind::Well
				? WellFacing
				: FacingTowards(CentreTile, InCentre);
			TestEq(Test, TEXT("%s: faces the well"), Building.Facing, ExpectedFacing);
		}

		for (int32 A = 0; A < InBuildings.Num(); ++A)
		{
			for (int32 B = A + 1; B < InBuildings.Num(); ++B)
			{
				const auto& First = InBuildings[A];
				const auto& Second = InBuildings[B];
				const int32 Gap = FootprintGap(First, Second);
				Test.TestTrue(FString::Printf(TEXT("%s: %s and %s leave a tile between them (gap %d)"), *InLabel,
					*UEnum::GetValueAsString(First.Kind), *UEnum::GetValueAsString(Second.Kind), Gap), Gap >= 1);
			}
		}
	}
}


BEGIN_DEFINE_SPEC(FVillageLayoutSpec, "ChillFarmGame.WorldGeneration.VillageLayout", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FVillageLayoutSpec)

void FVillageLayoutSpec::Define()
{
	using namespace VillageLayoutSpecPrivate;

	Describe("A flat map", [this]()
	{
		It("lays one of each kind out on the whole map", [this]()
		{
			const auto Grid = MakeSquareMap(FlatMapSize, TEXT('G'));
			const auto Centre = FIntPoint(FlatCentre, FlatCentre);
			const auto Buildings = VillageLayout::Build(Grid, Centre, FlatSeed);

			const auto* Well = FindKind(Buildings, EVillageBuildingKind::Well);
			TestTrue(TEXT("The well is there"), Well != nullptr);
			if (Well)
			{
				TestEq(*this, TEXT("Well tile"), Well->NW, Centre);
				TestEq(*this, TEXT("Well size"), Well->Size, FIntPoint(WellSide, WellSide));
				TestEq(*this, TEXT("Well facing"), Well->Facing, WellFacing);
			}

			const auto* Board = FindKind(Buildings, EVillageBuildingKind::Noticeboard);
			TestTrue(TEXT("The noticeboard is there"), Board != nullptr);
			if (Board)
			{
				TestEq(*this, TEXT("Noticeboard tile"), Board->NW, Centre + FIntPoint(NoticeboardOffset, 0));
				TestEq(*this, TEXT("Noticeboard size"), Board->Size, FIntPoint(NoticeboardSide, NoticeboardSide));
				TestEq(*this, TEXT("Noticeboard facing"), Board->Facing, FacingTowards(Centre + FIntPoint(NoticeboardOffset, 0), Centre));
			}

			TestEq(*this, TEXT("General stores"), CountKind(Buildings, EVillageBuildingKind::GeneralStore), 1);
			TestEq(*this, TEXT("Smithies"), CountKind(Buildings, EVillageBuildingKind::Smithy), 1);
			TestEq(*this, TEXT("Seed stalls"), CountKind(Buildings, EVillageBuildingKind::SeedStall), 1);
			TestEq(*this, TEXT("Feed stores"), CountKind(Buildings, EVillageBuildingKind::FeedStore), 1);
			const auto Houses = CountKind(Buildings, EVillageBuildingKind::House);
			TestTrue(FString::Printf(TEXT("Houses: %d"), Houses), Houses >= HouseMin && Houses <= HouseMax);

			CheckLayoutRules(*this, Grid, Centre, Buildings, TEXT("flat map"), Grid.GetTile(Centre).Height);
		});

		It("keeps every rule for seeds 1 to 20", [this]()
		{
			const auto Grid = MakeSquareMap(FlatMapSize, TEXT('G'));
			const auto Centre = FIntPoint(FlatCentre, FlatCentre);

			TSet<FString> Signatures;
			TSet<int32> HouseCounts;
			for (int32 Seed = SeedFirst; Seed <= SeedLast; ++Seed)
			{
				const auto Buildings = VillageLayout::Build(Grid, Centre, Seed);
				const FString Label = FString::Printf(TEXT("seed %d"), Seed);
				CheckLayoutRules(*this, Grid, Centre, Buildings, Label, Grid.GetTile(Centre).Height);

				TestTrue(FString::Printf(TEXT("%s: well and noticeboard"), *Label),
					FindKind(Buildings, EVillageBuildingKind::Well) && FindKind(Buildings, EVillageBuildingKind::Noticeboard));
				for (const auto Kind : { EVillageBuildingKind::GeneralStore, EVillageBuildingKind::Smithy,
					EVillageBuildingKind::SeedStall, EVillageBuildingKind::FeedStore })
				{
					TestEq(*this, FString::Printf(TEXT("%s: %s"), *Label, *UEnum::GetValueAsString(Kind)),
						CountKind(Buildings, Kind), 1);
				}

				HouseCounts.Add(CountKind(Buildings, EVillageBuildingKind::House));
				Signatures.Add(DescribeBuildings(Buildings));
			}

			TestTrue(FString::Printf(TEXT("Different layouts: %d"), Signatures.Num()), Signatures.Num() >= 2);
			TestTrue(TEXT("Two houses occur"), HouseCounts.Contains(HouseMin));
			TestTrue(TEXT("Three houses occur"), HouseCounts.Contains(HouseMax));
		});

		It("gives the same buildings in the same order for the same seed", [this]()
		{
			const auto Grid = MakeSquareMap(FlatMapSize, TEXT('G'));
			const auto Centre = FIntPoint(FlatCentre, FlatCentre);

			for (const int32 Seed : { FlatSeed, OtherSeed, SeedLast })
			{
				const auto First = VillageLayout::Build(Grid, Centre, Seed);
				const auto Second = VillageLayout::Build(Grid, Centre, Seed);
				TestTrue(FString::Printf(TEXT("seed %d"), Seed),
					First.Num() == Second.Num() && DescribeBuildings(First) == DescribeBuildings(Second));
				for (int32 Index = 0; Index < First.Num(); ++Index)
				{
					TestEq(*this, TEXT("Kind"), First[Index].Kind, Second[Index].Kind);
					TestEq(*this, TEXT("Tile"), First[Index].NW, Second[Index].NW);
					TestEq(*this, TEXT("Facing"), First[Index].Facing, Second[Index].Facing);
				}
			}
		});
	});

	Describe("A bad centre", [this]()
	{
		It("gives nothing when the centre is water, outside the map or not buildable", [this]()
		{
			const auto Water = MakeSquareMap(SmallMapSize, TEXT('W'));
			TestEq(*this, TEXT("All water"), VillageLayout::Build(Water, FIntPoint(SmallMapSize / 2, SmallMapSize / 2), FlatSeed).Num(), 0);

			auto WetCentre = MakeSquareMap(SmallMapSize, TEXT('G'));
			WetCentre.ApplyMutation(FIntPoint(SmallMapSize / 2, SmallMapSize / 2), FTileMutation().SetType(ETileType::Water));
			TestEq(*this, TEXT("Water centre"), VillageLayout::Build(WetCentre, FIntPoint(SmallMapSize / 2, SmallMapSize / 2), FlatSeed).Num(), 0);

			auto WetCentreFlag = MakeSquareMap(SmallMapSize, TEXT('G'));
			WetCentreFlag.ApplyMutation(FIntPoint(SmallMapSize / 2, SmallMapSize / 2), FTileMutation().SetFlag(ETileFlags::Occupied, true));
			TestEq(*this, TEXT("Occupied centre"), VillageLayout::Build(WetCentreFlag, FIntPoint(SmallMapSize / 2, SmallMapSize / 2), FlatSeed).Num(), 0);

			const auto Grass = MakeSquareMap(SmallMapSize, TEXT('G'));
			TestEq(*this, TEXT("Centre left of the map"), VillageLayout::Build(Grass, FIntPoint(-1, 0), FlatSeed).Num(), 0);
			TestEq(*this, TEXT("Centre right of the map"), VillageLayout::Build(Grass, FIntPoint(SmallMapSize, 0), FlatSeed).Num(), 0);
			TestEq(*this, TEXT("Centre above the map"), VillageLayout::Build(Grass, FIntPoint(0, -1), FlatSeed).Num(), 0);
			TestEq(*this, TEXT("Centre below the map"), VillageLayout::Build(Grass, FIntPoint(0, SmallMapSize), FlatSeed).Num(), 0);
		});
	});

	Describe("A tight map", [this]()
	{
		It("keeps only the well and the noticeboard on a 5x5 island", [this]()
		{
			const auto Grid = MakeIslandMap(IslandMapSize, IslandCentre, IslandSide);
			const auto Centre = FIntPoint(IslandCentre, IslandCentre);
			const auto Buildings = VillageLayout::Build(Grid, Centre, FlatSeed);
			TestEq(*this, TEXT("Buildings"), Buildings.Num(), 2);
			TestEq(*this, TEXT("Well"), CountKind(Buildings, EVillageBuildingKind::Well), 1);
			TestEq(*this, TEXT("Noticeboard"), CountKind(Buildings, EVillageBuildingKind::Noticeboard), 1);
			TestEq(*this, TEXT("General store"), CountKind(Buildings, EVillageBuildingKind::GeneralStore), 0);
			TestEq(*this, TEXT("Smithy"), CountKind(Buildings, EVillageBuildingKind::Smithy), 0);
			TestEq(*this, TEXT("Seed stall"), CountKind(Buildings, EVillageBuildingKind::SeedStall), 0);
			TestEq(*this, TEXT("Feed store"), CountKind(Buildings, EVillageBuildingKind::FeedStore), 0);
			TestEq(*this, TEXT("House"), CountKind(Buildings, EVillageBuildingKind::House), 0);
			CheckLayoutRules(*this, Grid, Centre, Buildings, TEXT("island"), Grid.GetTile(Centre).Height);
		});
	});

	Describe("A road", [this]()
	{
		It("never covers a road tile", [this]()
		{
			const auto Grid = MakeRoadRingMap(RingMapSize, RingCentre, RingRadius);
			const auto Centre = FIntPoint(RingCentre, RingCentre);

			for (int32 Seed = SeedFirst; Seed <= SeedLast; ++Seed)
			{
				const auto Buildings = VillageLayout::Build(Grid, Centre, Seed);
				for (const auto& Building : Buildings)
				{
					bool bCoversRoad = false;
					for (int32 Y = Building.NW.Y; Y < Building.NW.Y + Building.Size.Y; ++Y)
					{
						for (int32 X = Building.NW.X; X < Building.NW.X + Building.Size.X; ++X)
						{
							if (Grid.GetTile(FIntPoint(X, Y)).Type == ETileType::Road) bCoversRoad = true;
						}
					}
					TestFalse(FString::Printf(TEXT("seed %d: %s %s"), Seed, *UEnum::GetValueAsString(Building.Kind), *ToTestString(Building.NW)), bCoversRoad);
				}
				CheckLayoutRules(*this, Grid, Centre, Buildings, FString::Printf(TEXT("road ring seed %d"), Seed), Grid.GetTile(Centre).Height);
			}
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
