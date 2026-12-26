// Specs for the town as the first village: its ground stays clear, its fences stop people, its people get to their
// shops over more than one level, and its buildings are drawn on plots that are not square.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "CropType.h"
#include "FarmCalendar.h"
#include "FarmModels.h"
#include "FarmerTestWorld.h"
#include "ResourceSubsystem.h"
#include "ResourceType.h"
#include "TileReachability.h"
#include "TileTestUtils.h"
#include "TileWorldSubsystem.h"
#include "TownLayout.h"
#include "Village.h"
#include "VillageBoxes.h"
#include "VillageDays.h"
#include "VillageGardens.h"
#include "VillageLayout.h"
#include "VillageModels.h"
#include "VillagePeople.h"
#include "VillagePlan.h"
#include "VillageSchedule.h"
#include "VillageSubsystem.h"
#include "VillageWalk.h"
#include "VillagerPosts.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/StaticMesh.h"

using namespace TileTestUtils;

namespace TownVillageSpecPrivate
{
	constexpr int32 MapSide = 180;
	constexpr int32 Seeds = 6;
	const FIntPoint TownMiddle(80, 80);

	// Meadow, in terraces a level apart with ramps between them when asked.
	FTileGrid MakeLand(bool bInTerraces)
	{
		constexpr int32 Terrace = 22;
		FTileGrid Grid(MakeLayout(MapSide, MapSide));
		for (int32 Y = 0; Y < MapSide; ++Y)
		{
			for (int32 X = 0; X < MapSide; ++X)
			{
				auto Mutation = FTileMutation().SetType(ETileType::Grass).SetBiome(EBiomeType::Plains).SetHeight(bInTerraces ? 1 + X / Terrace : 2);
				const auto bEdge = X % Terrace == Terrace - 1 && X < MapSide - 1;
				if (bInTerraces && bEdge && Y % 14 < 3) Mutation.SetSlope(TileData::MakeEdgeSlope(FIntPoint(1, 0)));
				Grid.ApplyMutation(FIntPoint(X, Y), Mutation);
			}
		}
		return Grid;
	}

	FTownPlan MakeTown(const FTileGrid& InGrid, int32 InSeed)
	{
		FTownInput Input;
		Input.Centre = TownMiddle;
		Input.Farm = FIntPoint(14, 70);
		Input.Seed = InSeed;
		return TownLayout::Build(InGrid, Input, {});
	}

	void Occupy(FTileGrid& OutGrid, const FVillagePlan& InVillage)
	{
		const auto Mutation = FTileMutation().SetFlag(ETileFlags::Occupied, true);
		for (const auto& Tile : InVillage.Fences) OutGrid.ApplyMutation(Tile, Mutation);
		for (const auto& Tile : InVillage.Gardens) OutGrid.ApplyMutation(Tile, Mutation);
		if (InVillage.Tree != FIntPoint::NoneValue) OutGrid.ApplyMutation(InVillage.Tree, Mutation);
		for (const auto& Building : InVillage.Buildings)
		{
			for (int32 Y = Building.NW.Y; Y <= Building.GetMax().Y; ++Y)
			{
				for (int32 X = Building.NW.X; X <= Building.GetMax().X; ++X) OutGrid.ApplyMutation(FIntPoint(X, Y), Mutation);
			}
		}
	}

	FVillageBuilding MakePlot(EVillageBuildingKind InKind, const FIntPoint& InSize, ETileDirection InFacing)
	{
		return { InKind, FIntPoint(10, 20), InSize, InFacing };
	}

	constexpr ETileDirection AllFacings[] = { ETileDirection::North, ETileDirection::East, ETileDirection::South, ETileDirection::West };
}


BEGIN_DEFINE_SPEC(FTownVillageSpec, "ChillFarmGame.World.TownVillage", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FTownVillageSpec)

void FTownVillageSpec::Define()
{
	using namespace TownVillageSpecPrivate;

	Describe("The plan", [this]()
	{
		It("puts the town first, with every building and piece of ground it was laid out with", [this]()
		{
			const auto Grid = MakeLand(false);
			const auto Town = MakeTown(Grid, 1);
			const FIntPoint Elsewhere(165, 165);
			const auto Plan = VillagePlan::Plan(Grid, { Elsewhere }, 1, {}, {}, &Town);
			if (!TestEq(*this, TEXT("Villages"), Plan.Villages.Num(), 2)) return;

			const auto& First = Plan.Villages[0];
			TestEq(*this, TEXT("Centre"), First.Centre, Town.Centre);
			TestEq(*this, TEXT("The other"), Plan.Villages[1].Centre, Elsewhere);
			TestEq(*this, TEXT("Open ground"), First.OpenGround.Num(), Town.StreetTiles.Num() + Town.SquareTiles.Num() + Town.GreenTiles.Num() + Town.PathTiles.Num());
			TestEq(*this, TEXT("Gardens"), First.Gardens.Num(), Town.GardenTiles.Num());
			TestEq(*this, TEXT("Fences"), First.Fences.Num(), Town.FenceTiles.Num());
			if (!TestEq(*this, TEXT("Buildings"), First.Buildings.Num(), Town.Buildings.Num())) return;
			for (int32 Index = 0; Index < Town.Buildings.Num(); ++Index)
			{
				TestEq(*this, TEXT("Kind"), static_cast<int32>(First.Buildings[Index].Kind), static_cast<int32>(Town.Buildings[Index].Kind));
				TestEq(*this, TEXT("Place"), First.Buildings[Index].NW, Town.Buildings[Index].NW);
			}
			TestTrue(TEXT("An inn"), First.Buildings.ContainsByPredicate([](const FVillageBuilding& InBuilding) { return InBuilding.Kind == EVillageBuildingKind::Inn; }));
		});

		It("keeps a village off the town's ground", [this]()
		{
			const auto Grid = MakeLand(false);
			const auto Town = MakeTown(Grid, 2);
			TestEq(*this, TEXT("None in the square"), VillagePlan::Plan(Grid, { Town.Centre }, 2, {}, {}, &Town).Villages.Num(), 1);
		});

		It("is what it was without a town", [this]()
		{
			const auto Grid = MakeLand(false);
			const FTownPlan NoTown;
			const auto With = VillagePlan::Plan(Grid, { TownMiddle }, 3, {}, {}, &NoTown);
			const auto Without = VillagePlan::Plan(Grid, { TownMiddle }, 3, {});
			if (!TestEq(*this, TEXT("Villages"), With.Villages.Num(), 1)) return;
			TestEq(*this, TEXT("Buildings"), With.Villages[0].Buildings.Num(), Without.Villages[0].Buildings.Num());
			TestTrue(TEXT("No fences"), With.Villages[0].Fences.IsEmpty());
		});
	});

	It("clears the town's ground, keeps it clear and makes the fences stop people", [this]()
	{
		auto Grid = MakeLand(false);
		const auto Town = MakeTown(Grid, 1);
		auto* Rock = NewObject<UResourceTypeData>();
		TArray<FTileResource> Placed;
		const FIntPoint Far(2, 2);
		for (const auto& Tile : { Town.StreetTiles[0], Town.GreenTiles[0], Town.GardenTiles[0], Town.FenceTiles[0], Town.Buildings[5].NW, Far })
		{
			Grid.ApplyMutation(Tile, FTileMutation().SetFlag(ETileFlags::Occupied, true));
			auto& Resource = Placed.AddDefaulted_GetRef();
			Resource.Tile = Tile;
			Resource.Type = Rock;
		}
		auto* Tiles = NewObject<UTileWorldSubsystem>();
		Tiles->SetGrid(MoveTemp(Grid));
		auto* Resources = NewObject<UResourceSubsystem>();
		Resources->BindToTileWorld(*Tiles);
		Resources->SetGeneratedResources(Placed);
		auto* Villages = NewObject<UVillageSubsystem>();
		Villages->BindToTileWorld(*Tiles);
		Villages->BuildPlan(Tiles->GetGrid(), {}, 1, {}, &Town);

		TestEq(*this, TEXT("Resources left"), Resources->GetResources().Num(), 1);
		TestTrue(TEXT("The one outside"), Resources->HasResource(Far));
		const auto IsTaken = [Tiles](const FIntPoint& InTile) { return Tiles->GetGrid().GetTile(InTile).HasFlag(ETileFlags::Occupied); };
		for (const auto* Yard : { &Town.FenceTiles, &Town.GardenTiles })
		{
			for (const auto& Tile : *Yard) TestTrue(TEXT("Yard closed"), IsTaken(Tile) && Villages->IsBuiltOn(Tile));
		}
		for (const auto* Ground : { &Town.StreetTiles, &Town.SquareTiles, &Town.GreenTiles, &Town.PathTiles })
		{
			for (const auto& Tile : *Ground)
			{
				if (IsTaken(Tile) != (Tile == Town.Green)) AddError(TEXT("Closed ground, or no tree, at ") + ToTestString(Tile));
				if (!Resources->GetKeepClear().Contains(Tile)) AddError(TEXT("Something can grow at ") + ToTestString(Tile));
			}
		}
		TestTrue(TEXT("No trees in gardens"), Resources->GetKeepClear().Includes(TSet<FIntPoint>(Town.GardenTiles)));
		const auto* Found = Villages->FindBuilding(Town.Buildings[5].NW);
		TestTrue(TEXT("Found by its tile"), Found && Found->NW == Town.Buildings[5].NW);
		TestNull(TEXT("No building at a fence"), Villages->FindBuilding(Town.FenceTiles[0]));
	});

	Describe("The gardens", [this]()
	{
		It("grow the season's crops in rows, from sprouts to ripe", [this]()
		{
			// Two gardens side by side with a tile between them.
			TArray<FIntPoint> Tiles;
			for (int32 Y = 0; Y < 4; ++Y)
			{
				for (int32 X = 0; X < 11; ++X) if (X != 5) Tiles.Add(FIntPoint(X, Y));
			}
			constexpr int32 LastOfSpring = FarmCalendar::DaysPerSeason;
			const auto Early = VillageGardens::Plant(Tiles, 1, 7);
			const auto Late = VillageGardens::Plant(Tiles, LastOfSpring, 7);
			TestTrue(TEXT("Most of the ground is planted"), Early.Num() > Tiles.Num() / 2);
			if (!TestEq(*this, TEXT("The same places all season"), Late.Num(), Early.Num())) return;
			TMap<FIntPoint, const UCropType*> Rows;
			for (int32 Index = 0; Index < Early.Num(); ++Index)
			{
				TestTrue(TEXT("In the garden"), Tiles.Contains(Early[Index].Tile));
				TestTrue(TEXT("In season"), Early[Index].Type->GrowsIn(EFarmSeason::Spring));
				TestTrue(TEXT("The same crop all season"), Late[Index].Type == Early[Index].Type && Late[Index].Tile == Early[Index].Tile);
				TestTrue(TEXT("Young at first"), Early[Index].Stage < Early[Index].Type->Stages.Num() - 1);
				TestEq(*this, TEXT("Ripe at the end"), Late[Index].Stage, Late[Index].Type->Stages.Num() - 1);
				const auto*& Row = Rows.FindOrAdd(FIntPoint(Early[Index].Tile.X > 5 ? 1 : 0, Early[Index].Tile.Y));
				TestTrue(TEXT("One crop to a row"), !Row || Row == Early[Index].Type);
				Row = Early[Index].Type;
			}
			for (const auto& Crop : VillageGardens::Plant(Tiles, FarmCalendar::DaysPerSeason * 3 + 5, 7))
			{
				TestTrue(TEXT("Winter crops in winter"), Crop.Type->GrowsIn(EFarmSeason::Winter));
			}
			TestTrue(TEXT("No gardens, no crops"), VillageGardens::Plant({}, 1, 7).IsEmpty());
		});
	});

	Describe("The people", [this]()
	{
		It("stand at their shops and walk there from home, on flat land and over terraces", [this]()
		{
			int32 OtherLevels = 0;
			for (const auto bTerraces : { false, true })
			{
				for (int32 Seed = 1; Seed <= Seeds; ++Seed)
				{
					auto Grid = MakeLand(bTerraces);
					const auto Village = VillagePlan::FromTown(MakeTown(Grid, Seed));
					Occupy(Grid, Village);
					const auto Where = FString::Printf(TEXT("%s, seed %d"), bTerraces ? TEXT("terraces") : TEXT("flat"), Seed);

					constexpr int32 OpenDay = 2;
					const auto Home = VillagePosts::GetPosts(Village, Grid, OpenDay, 7.f, false, VillageSchedule::GetShopHours());
					const auto Work = VillagePosts::GetPosts(Village, Grid, OpenDay, 10.f, false, VillageSchedule::GetShopHours());
					const auto Lunch = VillagePosts::GetPosts(Village, Grid, OpenDay, 12.5f, false, VillageSchedule::GetShopHours());
					const int32 Square = Grid.GetTile(Village.Centre).Height;
					for (int32 Villager = 0; Villager < VillagePosts::GetVillagerCount(Village); ++Villager)
					{
						const auto Who = FString::Printf(TEXT("%s, villager %d"), *Where, Villager);
						if (Villager < VillageSchedule::ShopkeeperCount) TestFalse(Who + TEXT(" is at work"), Work[Villager].bIndoors);
						TestFalse(Who + TEXT(" is on the square"), Lunch[Villager].bIndoors);
						OtherLevels += Grid.GetTile(Work[Villager].Tile).Height != Square ? 1 : 0;
						TestTrue(Who + TEXT(" gets to work"), VillageWalk::FindRoute(Grid, Home[Villager].Tile, Work[Villager].Tile).bFound);
						TestTrue(Who + TEXT(" gets to the square"), VillageWalk::FindRoute(Grid, Home[Villager].Tile, Lunch[Villager].Tile).bFound);
					}
				}
			}
			TestTrue(TEXT("Some work on another level than the square"), OtherLevels > 0);
		});

		It("are many, and nobody takes another's place all day", [this]()
		{
			const auto Shop = VillageSchedule::GetShopHours();
			int32 Visits = 0;
			int32 Before = 0;
			for (const auto bTerraces : { false, true })
			{
				for (int32 Seed = 1; Seed <= Seeds; ++Seed)
				{
					auto Grid = MakeLand(bTerraces);
					const auto Village = VillagePlan::FromTown(MakeTown(Grid, Seed));
					Occupy(Grid, Village);
					if (!TestEq(*this, TEXT("People"), VillagePosts::GetVillagerCount(Village), VillageSchedule::TownsfolkCount)) return;

					const auto Spots = VillagePosts::FindSpots(Village, Grid);
					const auto Folk = VillagePeople::Make(Seed, VillageSchedule::TownsfolkCount);
					constexpr int32 DaysToTry = 10;
					for (int32 Day = 1; Day <= DaysToTry; ++Day)
					{
						const auto Plan = VillageDays::Make(Folk, Seed, Day);
						for (auto Hour = 6.f; Hour < 24.f; Hour += 0.5f)
						{
							TMap<FIntPoint, int32> Taken;
							for (int32 Villager = 0; Villager < Folk.People.Num(); ++Villager)
							{
								const auto Post = VillagePosts::GetPlannedPost(Villager, Village, Grid, Plan, Spots, Hour, false, Shop);
								const auto What = FString::Printf(TEXT("%s, seed %d, day %d, hour %.1f, villager %d"), bTerraces ? TEXT("terraces") : TEXT("flat"), Seed, Day, Hour, Villager);
								const auto* Outing = Plan.Find(Villager, Hour);
								if (Outing && Outing->Activity == EVillageActivity::Visit)
								{
									++Visits;
									const auto Host = VillagePosts::GetPlannedPost(Outing->With, Village, Grid, Plan, Spots, Hour, false, Shop);
									const auto Apart = Post.Tile - Host.Tile;
									constexpr int32 Near = 5;
									Before += !Post.bIndoors && !Host.bIndoors && FMath::Max(FMath::Abs(Apart.X), FMath::Abs(Apart.Y)) <= Near ? 1 : 0;
								}
								if (Post.bIndoors) continue;

								if (const auto* Other = Taken.Find(Post.Tile))
								{
									AddError(FString::Printf(TEXT("%s: on the tile of villager %d, %s"), *What, *Other, *Post.Tile.ToString()));
									return;
								}
								Taken.Add(Post.Tile, Villager);
								if (!TestTrue(What + TEXT(": dry and free"), VillageWalk::IsFree(Grid, Post.Tile))) return;
							}
						}
					}
				}
			}
			AddInfo(FString::Printf(TEXT("%d of %d visits are at the shop"), Before, Visits));
			TestTrue(TEXT("Most visits are at the shop"), Visits > 0 && Before * 10 >= Visits * 9);
		});

		It("all come with the village itself", [this]()
		{
			for (const auto bTown : { false, true })
			{
				const FFarmerTestWorld Test;
				auto Grid = MakeLand(false);
				auto Plan = VillagePlan::FromTown(MakeTown(Grid, 1));
				if (!bTown)
				{
					Plan = {};
					Plan.Centre = TownMiddle;
					Plan.Buildings = VillageLayout::Build(Grid, Plan.Centre, 1);
				}
				Occupy(Grid, Plan);
				Test.World->GetSubsystem<UTileWorldSubsystem>()->SetGrid(MoveTemp(Grid));
				auto* Village = Test.World->SpawnActor<AVillage>();
				if (!TestNotNull(TEXT("Village"), Village)) return;
				Village->Build(Plan, true);

				const int32 Count = bTown ? VillageSchedule::TownsfolkCount : VillageSchedule::VillagerCount;
				TestEq(*this, TEXT("People"), Village->GetVillagerCount(), Count);
				TestEq(*this, TEXT("Posts"), Village->GetPosts().Num(), Count);
				TArray<USkeletalMeshComponent*> Figures;
				Village->GetComponents(Figures);
				TestEq(*this, TEXT("Figures"), Figures.Num(), Count);
				for (const auto* Figure : Figures) TestTrue(TEXT("With a body and an idle pose"), Figure->GetSkeletalMeshAsset() && Figure->AnimationData.AnimToPlay);
			}
		});

		It("find a way between any two doors", [this]()
		{
			auto Grid = MakeLand(true);
			const auto Village = VillagePlan::FromTown(MakeTown(Grid, 1));
			Occupy(Grid, Village);
			const auto First = VillagePosts::GetDoorTile(Village.Buildings[2]);
			for (const auto& Building : Village.Buildings)
			{
				if (Building.Kind == EVillageBuildingKind::Well || Building.Kind == EVillageBuildingKind::Noticeboard) continue;
				const auto Door = VillagePosts::GetDoorTile(Building);
				TestTrue(TEXT("To ") + ToTestString(Door), VillageWalk::FindRoute(Grid, First, Door).bFound);
			}
		});

		It("take no walk in somebody's garden", [this]()
		{
			for (int32 Seed = 1; Seed <= Seeds; ++Seed)
			{
				auto Grid = MakeLand(false);
				const auto Village = VillagePlan::FromTown(MakeTown(Grid, Seed));
				Occupy(Grid, Village);
				const auto Spots = VillagePosts::FindSpots(Village, Grid);
				TestFalse(TEXT("Somewhere to go"), Spots.Stroll.IsEmpty());
				for (const auto& Spot : Spots.Stroll) TestFalse(TEXT("Garden"), Village.Gardens.Contains(Spot.Tile));
			}
		});
	});

	Describe("Plots that are not square", [this]()
	{
		It("are covered by their box whichever way it faces", [this]()
		{
			FTileGridLayout Layout;
			Layout.TileSize = 100.f;
			// An inn, 7 tiles across its front and 6 deep.
			for (const auto Facing : AllFacings)
			{
				const auto Front = TileData::GetDirectionOffset(Facing);
				const auto Inn = MakePlot(EVillageBuildingKind::Inn, Front.X != 0 ? FIntPoint(6, 7) : FIntPoint(7, 6), Facing);
				const auto Boxes = VillageBoxes::Place(Inn, Layout, 0);
				const auto Turned = FRotator(0.0, Boxes.Body.Yaw, 0.0).RotateVector(Boxes.Body.HalfSize).GetAbs();
				const auto Name = UEnum::GetValueAsString(Facing);
				TestTrue(Name + TEXT(" along X"), FMath::IsNearlyEqual(Turned.X, Inn.Size.X * 50.0 - VillageBoxes::FootprintMargin, 0.01));
				TestTrue(Name + TEXT(" along Y"), FMath::IsNearlyEqual(Turned.Y, Inn.Size.Y * 50.0 - VillageBoxes::FootprintMargin, 0.01));
				if (!TestTrue(Name + TEXT(" has a door"), Boxes.Door.IsSet())) continue;
				const auto ToDoor = Boxes.Door->Centre - Boxes.Body.Centre;
				TestTrue(Name + TEXT(" door on the front"), FMath::IsNearlyEqual(ToDoor.X * Front.X + ToDoor.Y * Front.Y, 290.0, 0.01));
			}
		});
	});

	Describe("The models", [this]()
	{
		It("fit the town's plots, and are missing where there is none yet", [this]()
		{
			const auto CheckFits = [this](EVillageBuildingKind InKind)
			{
				const auto Size = TownLayout::FootprintOf(static_cast<ETownBuildingKind>(InKind));
				const auto Look = VillageModels::GetLook(MakePlot(InKind, Size, ETileDirection::South), 100.f);
				const auto* Mesh = FarmModels::Find(Look.Name);
				if (!TestNotNull(UEnum::GetValueAsString(InKind), Mesh)) return;
				const auto Extent = Mesh->GetBoundingBox().GetSize() * Look.Scale;
				TestTrue(UEnum::GetValueAsString(InKind) + TEXT(" stays on its plot"), Extent.X <= Size.X * 100.0 + 5.0 && Extent.Y <= Size.Y * 100.0 + 5.0);
			};
			for (const auto Kind : { EVillageBuildingKind::Well, EVillageBuildingKind::MarketStall, EVillageBuildingKind::Barn, EVillageBuildingKind::Henhouse }) CheckFits(Kind);
			for (const auto Kind : { EVillageBuildingKind::Inn, EVillageBuildingKind::TownHall, EVillageBuildingKind::Chapel, EVillageBuildingKind::Bakery })
			{
				const auto Look = VillageModels::GetLook(MakePlot(Kind, TownLayout::FootprintOf(static_cast<ETownBuildingKind>(Kind)), ETileDirection::South), 100.f);
				TestNull(UEnum::GetValueAsString(Kind), FarmModels::Find(Look.Name));
			}
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
