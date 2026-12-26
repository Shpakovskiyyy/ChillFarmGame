// Specs for the finished models of the village buildings: which one, how big, which way and where it smokes.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "FarmModels.h"
#include "TileTestUtils.h"
#include "VillageLayout.h"
#include "VillageModels.h"
#include "VillagerPosts.h"

#include "Engine/StaticMesh.h"

using namespace TileTestUtils;

namespace VillageModelsSpecPrivate
{
	constexpr ETileDirection Facings[] = { ETileDirection::North, ETileDirection::East, ETileDirection::South, ETileDirection::West };

	FVillageBuilding MakeModelled(EVillageBuildingKind InKind, const FIntPoint& InNW, int32 InSide, ETileDirection InFacing = ETileDirection::South)
	{
		FVillageBuilding Building;
		Building.Kind = InKind;
		Building.NW = InNW;
		Building.Size = FIntPoint(InSide, InSide);
		Building.Facing = InFacing;
		return Building;
	}

	// A house drawn with a model.
	FVillageBuilding FindHouseLike(const TCHAR* InName, int32 InSide, ETileDirection InFacing)
	{
		constexpr int32 Tries = 60;
		for (int32 X = 4; X < Tries; ++X)
		{
			const auto House = MakeModelled(EVillageBuildingKind::House, FIntPoint(X, 9), InSide, InFacing);
			if (VillageModels::GetLook(House, 100.f).Name == InName) return House;
		}
		return {};
	}
}


BEGIN_DEFINE_SPEC(FVillageModelsSpec, "ChillFarmGame.WorldGeneration.VillageModels", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FVillageModelsSpec)

void FVillageModelsSpec::Define()
{
	using namespace VillageModelsSpecPrivate;

	It("has a model for every kind that stays on its footprint", [this]()
	{
		for (const auto Kind : VillageLayout::KindOrder())
		{
			// The well and the noticeboard reach over their one tile on purpose.
			if (VillageLayout::SizeOf(Kind).X == 1) continue;
			for (int32 X = 0; X < 12; ++X)
			{
				const auto Building = MakeModelled(Kind, FIntPoint(X, 3), VillageLayout::SizeOf(Kind).X);
				const auto Look = VillageModels::GetLook(Building, 100.f);
				const auto* Mesh = FarmModels::Find(Look.Name);
				if (!TestNotNull(*Look.Name.ToString(), Mesh)) continue;
				const auto Size = Mesh->GetBoundingBox().GetSize() * Look.Scale;
				const auto Side = FMath::Max(Size.X, Size.Y);
				TestTrue(*FString::Printf(TEXT("%s fits"), *Look.Name.ToString()), Side <= Building.Size.X * 100.0 + 1.0);
				TestTrue(*FString::Printf(TEXT("%s fills its plot"), *Look.Name.ToString()), Side >= Building.Size.X * 100.0 - 5.0);
			}
		}
	});

	It("leaves room to stand around the well", [this]()
	{
		const auto Look = VillageModels::GetLook(MakeModelled(EVillageBuildingKind::Well, FIntPoint(5, 5), 1), 100.f);
		const auto* Mesh = FarmModels::Find(Look.Name);
		if (!TestNotNull(TEXT("Well"), Mesh)) return;
		const auto Size = Mesh->GetBoundingBox().GetSize() * Look.Scale;
		TestTrue(TEXT("Half width"), Size.X * 0.5 < 80.0 && Size.Y * 0.5 < 80.0);
		TestTrue(TEXT("Taller than a villager"), Size.Z > 200.0);
	});

	It("gives the same house the same look, and not every house the same one", [this]()
	{
		TSet<FName> Looks;
		for (int32 X = 0; X < 40; ++X)
		{
			const auto House = MakeModelled(EVillageBuildingKind::House, FIntPoint(X, 7), VillageLayout::MinHouseSide);
			Looks.Add(VillageModels::GetLook(House, 100.f).Name);
			TestTrue(TEXT("Same again"), VillageModels::GetLook(House, 100.f).Name == VillageModels::GetLook(House, 100.f).Name);
		}
		TestEqual(TEXT("Looks"), Looks.Num(), 2);
	});

	It("turns the front of the model the way the building faces", [this]()
	{
		const FTileGridLayout Layout;
		for (const auto Facing : Facings)
		{
			const auto House = MakeModelled(EVillageBuildingKind::House, FIntPoint(4, 4), VillageLayout::MinHouseSide, Facing);
			const auto Front = VillageModels::GetTransform(House, Layout, 0).TransformVectorNoScale(FVector(0.0, 1.0, 0.0));
			const auto Offset = TileData::GetDirectionOffset(Facing);
			TestTrue(*UEnum::GetValueAsString(Facing), Front.Equals(FVector(Offset.X, Offset.Y, 0.0), 0.001));
		}
	});

	It("smokes from the farmhouse's chimney, over the house, and never from a lodge or a shop", [this]()
	{
		const FTileGridLayout Layout;
		for (const auto Facing : Facings)
		{
			const auto House = FindHouseLike(TEXT("Farmhouse"), VillageLayout::MinHouseSide, Facing);
			const auto Middle = VillageModels::GetTransform(House, Layout, 1).GetLocation();
			const auto Smoke = VillageModels::FindSmoke(House, Layout, 1);
			if (!TestTrue(TEXT("Smokes"), Smoke.IsSet())) return;
			const auto Offset = *Smoke - Middle;
			const auto Front = TileData::GetDirectionOffset(Facing);
			TestTrue(TEXT("Over the house"), FMath::Max(FMath::Abs(Offset.X), FMath::Abs(Offset.Y)) < House.Size.X * 50.0);
			TestTrue(TEXT("At the back"), Offset.X * Front.X + Offset.Y * Front.Y < 0.0);
			TestTrue(TEXT("Above the roof"), Offset.Z > 500.0);
			TestFalse(TEXT("Lodge"), VillageModels::FindSmoke(FindHouseLike(TEXT("LodgeStilt"), VillageLayout::MinHouseSide, Facing), Layout, 1).IsSet());
			TestFalse(TEXT("Smithy"), VillageModels::FindSmoke(MakeModelled(EVillageBuildingKind::Smithy, FIntPoint(4, 4), VillageLayout::SmithySide, Facing), Layout, 1).IsSet());
		}
	});

	It("puts the store's door right of its middle, seen from the front", [this]()
	{
		const auto Door = [](ETileDirection InFacing) { return VillagePosts::GetDoorTile(MakeModelled(EVillageBuildingKind::GeneralStore, FIntPoint(10, 10), 5, InFacing)); };
		TestEq(*this, TEXT("South"), Door(ETileDirection::South), FIntPoint(13, 15));
		TestEq(*this, TEXT("North"), Door(ETileDirection::North), FIntPoint(11, 9));
		TestEq(*this, TEXT("West"), Door(ETileDirection::West), FIntPoint(9, 13));
		TestEq(*this, TEXT("East"), Door(ETileDirection::East), FIntPoint(15, 11));
	});

	It("builds a smaller house where a full one has no room", [this]()
	{
		// Land for the well and one strip five tiles deep.
		constexpr int32 MapSize = 48;
		const FIntPoint Centre(24, 24);
		FTileGrid Grid(MakeLayout(MapSize, MapSize));
		for (int32 Y = 0; Y < MapSize; ++Y)
		{
			for (int32 X = 0; X < MapSize; ++X)
			{
				const auto bLand = (Y >= Centre.Y + 3 && Y < Centre.Y + 8) || FIntPoint(X, Y) == Centre;
				Grid.ApplyMutation(FIntPoint(X, Y), FTileMutation().SetType(bLand ? ETileType::Grass : ETileType::Water));
			}
		}
		int32 Houses = 0;
		for (int32 Seed = 1; Seed <= 10; ++Seed)
		{
			for (const auto& Building : VillageLayout::Build(Grid, Centre, Seed))
			{
				if (Building.Kind != EVillageBuildingKind::House) continue;
				TestEq(*this, TEXT("Side"), Building.Size, FIntPoint(VillageLayout::TightHouseSide, VillageLayout::TightHouseSide));
				++Houses;
			}
		}
		TestTrue(TEXT("Some houses"), Houses > 0);
	});

	It("gives the houses of a village different sizes on open land", [this]()
	{
		constexpr int32 MapSize = 48;
		FTileGrid Grid(MakeLayout(MapSize, MapSize));
		for (int32 Y = 0; Y < MapSize; ++Y)
		{
			for (int32 X = 0; X < MapSize; ++X) Grid.ApplyMutation(FIntPoint(X, Y), FTileMutation().SetType(ETileType::Grass));
		}
		TSet<int32> AllSides;
		for (int32 Seed = 1; Seed <= 20; ++Seed)
		{
			TSet<int32> Sides;
			int32 Houses = 0;
			for (const auto& Building : VillageLayout::Build(Grid, FIntPoint(24, 24), Seed))
			{
				if (Building.Kind != EVillageBuildingKind::House) continue;
				++Houses;
				Sides.Add(Building.Size.X);
				TestTrue(TEXT("Within the sizes"), Building.Size.X >= VillageLayout::MinHouseSide && Building.Size.X <= VillageLayout::MaxHouseSide);
			}
			TestEq(*this, *FString::Printf(TEXT("Seed %d: no two alike"), Seed), Sides.Num(), Houses);
			AllSides.Append(Sides);
		}
		TestEq(*this, TEXT("Every size turns up"), AllSides.Num(), VillageLayout::MaxHouseSide - VillageLayout::MinHouseSide + 1);
	});

	It("finds room for every building on a small island", [this]()
	{
		constexpr int32 MapSize = 48;
		constexpr int32 IslandRadius = 8;
		const FIntPoint Centre(24, 24);
		FTileGrid Grid(MakeLayout(MapSize, MapSize));
		for (int32 Y = 0; Y < MapSize; ++Y)
		{
			for (int32 X = 0; X < MapSize; ++X)
			{
				const auto bLand = FMath::Max(FMath::Abs(X - Centre.X), FMath::Abs(Y - Centre.Y)) <= IslandRadius;
				Grid.ApplyMutation(FIntPoint(X, Y), FTileMutation().SetType(bLand ? ETileType::Grass : ETileType::Water));
			}
		}
		for (int32 Seed = 1; Seed <= 20; ++Seed)
		{
			TMap<EVillageBuildingKind, int32> Counts;
			for (const auto& Building : VillageLayout::Build(Grid, Centre, Seed)) ++Counts.FindOrAdd(Building.Kind);
			for (const auto Kind : VillageLayout::KindOrder())
			{
				const int32 Fewest = Kind == EVillageBuildingKind::House ? VillageLayout::MinHouses : 1;
				TestTrue(FString::Printf(TEXT("Seed %d has %s"), Seed, *UEnum::GetValueAsString(Kind)), Counts.FindRef(Kind) >= Fewest);
			}
		}
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
