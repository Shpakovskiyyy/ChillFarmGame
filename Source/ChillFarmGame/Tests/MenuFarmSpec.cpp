// Specs for the farm behind the main menu: the land a save carries for it (SavedLand), a world that only shows
// a farm refusing to save it, and where the menu's farmer and camera go (MenuFarmRules).

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "BridgePlan.h"
#include "BridgeSubsystem.h"
#include "CropSubsystem.h"
#include "CropType.h"
#include "DayCycleSubsystem.h"
#include "FarmCalendar.h"
#include "FarmSaveGame.h"
#include "FarmSaveSubsystem.h"
#include "FarmlandRevert.h"
#include "MenuFarmRules.h"
#include "MenuHorizon.h"
#include "ResourceSubsystem.h"
#include "SavedLand.h"
#include "TileTerrain.h"
#include "TileWorldSubsystem.h"

#include "Kismet/GameplayStatics.h"
#include "ProceduralMeshComponent.h"

using namespace TileTestUtils;

namespace MenuFarmSpecPrivate
{
	constexpr int32 FieldSide = 41;
	const FIntPoint Middle(20, 20);

	FTileGrid MakeMeadow(int32 InSide = FieldSide)
	{
		auto Grid = FTileGrid(MakeLayout(InSide, InSide));
		for (int32 Y = 0; Y < InSide; ++Y)
		{
			for (int32 X = 0; X < InSide; ++X) Grid.ApplyMutation(FIntPoint(X, Y), FTileMutation().SetType(ETileType::Grass));
		}
		return Grid;
	}

	void Occupy(FTileGrid& InOutGrid, const FIntPoint& InTile)
	{
		InOutGrid.ApplyMutation(InTile, FTileMutation().SetFlag(ETileFlags::Occupied, true));
	}
}


BEGIN_DEFINE_SPEC(FMenuFarmSpec, "ChillFarmGame.UI.MenuFarm", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FMenuFarmSpec)

void FMenuFarmSpec::Define()
{
	using namespace MenuFarmSpecPrivate;

	Describe("The saved land", [this]()
	{
		It("takes whole chunks around the player, cut off at the map's edges", [this]()
		{
			const auto Inside = SavedLand::GetWindow(FIntPoint(1024, 1024), FIntPoint(500, 500));
			TestEq(*this, TEXT("First"), Inside.Min, FIntPoint(352, 352));
			TestEq(*this, TEXT("End"), Inside.Max, FIntPoint(640, 640));

			const auto Corner = SavedLand::GetWindow(FIntPoint(1000, 1000), FIntPoint(10, 990));
			TestEq(*this, TEXT("First in the corner"), Corner.Min, FIntPoint(0, 832));
			TestEq(*this, TEXT("End in the corner"), Corner.Max, FIntPoint(160, 1000));
		});

		It("comes back tile by tile at the same coordinates, with nothing outside", [this]()
		{
			auto Grid = MakeMeadow();
			auto Mutation = FTileMutation().SetType(ETileType::Farmland);
			Mutation.SetHeight(3).SetFertility(40).SetMoisture(50).SetWater(60).SetFlag(ETileFlags::Occupied, true);
			Grid.ApplyMutation(FIntPoint(12, 13), Mutation);

			auto* Type = NewObject<UResourceTypeData>();
			TMap<FIntPoint, FTileResource> Resources;
			for (const auto& Tile : { FIntPoint(12, 14), FIntPoint(30, 30) }) Resources.Add(Tile, { Tile, Type, 2, 1234, 0.5f });

			FSavedLand Land;
			SavedLand::Pack(Grid, Resources, FIntRect(10, 11, 20, 22), Land);
			FTileGrid Back;
			TArray<FTileResource> Standing;
			if (!TestTrue(TEXT("Unpacked"), SavedLand::Unpack(Land, Back, Standing))) return;

			TestEq(*this, TEXT("Map size"), Back.GetSize(), Grid.GetSize());
			TestTrue(TEXT("Same places"), Back.GetLayout().TileCenter(Middle, 2) == Grid.GetLayout().TileCenter(Middle, 2));
			for (int32 Y = 0; Y < FieldSide; ++Y)
			{
				for (int32 X = 0; X < FieldSide; ++X)
				{
					const auto Tile = FIntPoint(X, Y);
					const auto Expected = Land.Contains(Tile) ? Grid.GetTile(Tile) : FTileData();
					if (Back.GetTile(Tile) != Expected) AddError(FString::Printf(TEXT("Tile (%d, %d) differs"), X, Y));
				}
			}
			if (!TestEq(*this, TEXT("Resources inside"), Standing.Num(), 1)) return;
			TestEq(*this, TEXT("Where"), Standing[0].Tile, FIntPoint(12, 14));
			TestTrue(TEXT("Type"), Standing[0].Type == Type);
			TestTrue(TEXT("Look"), Standing[0].Variant == 2 && Standing[0].Seed == 1234 && Standing[0].Growth == 0.5f);
		});

		It("is refused when it is missing or broken", [this]()
		{
			FTileGrid Grid;
			TArray<FTileResource> Standing;
			TestFalse(TEXT("A save from before"), SavedLand::Unpack(FSavedLand(), Grid, Standing));

			FSavedLand Land;
			SavedLand::Pack(MakeMeadow(), {}, FIntRect(0, 0, 10, 10), Land);
			auto Larger = Land;
			Larger.End = FIntPoint(20, 20);
			TestFalse(TEXT("Fewer tiles than it says"), SavedLand::Unpack(Larger, Grid, Standing));
			auto Outside = Land;
			Outside.First = FIntPoint(-1, 0);
			TestFalse(TEXT("Outside the map"), SavedLand::Unpack(Outside, Grid, Standing));
			TestTrue(TEXT("The grid is left alone"), Grid.IsEmpty());
		});

		It("fits a whole window into a small part of a megabyte", [this]()
		{
			FSavedLand Land;
			SavedLand::Pack(MakeMeadow(288), {}, FIntRect(0, 0, 288, 288), Land);
			TestTrue(TEXT("Compressed"), Land.Data.Num() < 100 * 1024);
		});
	});

	Describe("A world that only shows a farm", [this]()
	{
		It("gets the land, its crops and the moment, and never writes a save", [this]()
		{
			auto* Save = NewObject<UFarmSaveGame>();
			auto Grid = MakeMeadow();
			Grid.ApplyMutation(Middle, FTileMutation().SetType(ETileType::Farmland));
			SavedLand::Pack(Grid, {}, FIntRect(10, 10, 30, 30), Save->Land);
			Save->Day = 7;
			Save->SecondsIntoDay = 120.f;
			for (const auto& Tile : { Middle, FIntPoint(35, 35) })
			{
				auto& Crop = Save->Crops.AddDefaulted_GetRef();
				Crop.Coordinates = Tile;
				Crop.Type = FSoftObjectPath(GetDefault<UCropType>());
				auto& Neglect = Save->Neglect.AddDefaulted_GetRef();
				Neglect.Coordinates = Tile;
				Neglect.Nights = 1;
			}

			auto* Tiles = NewObject<UTileWorldSubsystem>();
			auto* Crops = NewObject<UCropSubsystem>();
			Crops->BindToTileWorld(*Tiles);
			auto* Resources = NewObject<UResourceSubsystem>();
			Resources->BindToTileWorld(*Tiles);
			auto* Days = NewObject<UDayCycleSubsystem>();
			Days->Bind(*Tiles, *Crops);
			auto* Weeds = NewObject<UFarmlandRevertSubsystem>();
			Weeds->Bind(*Tiles, *Crops);
			auto* Saves = NewObject<UFarmSaveSubsystem>();
			Saves->Bind(*Tiles, *Crops, Days, Weeds, Resources);
			Saves->SetReadOnly();

			if (!TestTrue(TEXT("Shown"), Saves->ShowLand(*Save))) return;
			TestEq(*this, TEXT("Map size"), Tiles->GetGrid().GetSize(), FIntPoint(FieldSide, FieldSide));
			TestEq(*this, TEXT("Crops on the land"), Crops->GetCrops().Num(), 1);
			TestEq(*this, TEXT("Neglected fields on the land"), Weeds->GetTrackedCount(), 1);
			TestEq(*this, TEXT("Day"), Days->GetDay(), 7);
			TestTrue(TEXT("Time"), Days->GetSecondsIntoDay() == 120.f);

			const FString Slot(TEXT("MenuFarmSpec"));
			AddExpectedError(TEXT("this world only shows a farm"), EAutomationExpectedErrorFlags::Contains, 1);
			TestFalse(TEXT("Not saved"), Saves->SaveToSlot(Slot));
			TestFalse(TEXT("No file"), UGameplayStatics::DoesSaveGameExist(Slot, 0));
		});
	});

	Describe("The view", [this]()
	{
		It("shows a save from before sunrise by the first light, and any later one as it was", [this]()
		{
			// A day is 6:00 to 26:00.
			TestEqual(TEXT("6:00, sunrise at 6:30"), MenuFarmRules::GetShownTimeOfDay01(0.f, 6.5f), 0.1f, 0.001f);
			TestEqual(TEXT("16:00"), MenuFarmRules::GetShownTimeOfDay01(0.5f, 6.5f), 0.5f, 0.001f);
			TestEqual(TEXT("Night"), MenuFarmRules::GetShownTimeOfDay01(0.9f, 6.5f), 0.9f, 0.001f);
		});

		It("rests where the player was on open land", [this]()
		{
			const auto Grid = MakeMeadow(200);
			const auto Player = FIntPoint(100, 100);
			const auto View = MenuFarmRules::FindView({ Grid }, Player);
			if (!TestTrue(TEXT("Found"), View.IsSet())) return;
			TestEq(*this, TEXT("Tile"), View->Tile, Player);
			TestTrue(TEXT("Resting"), View->Activity == EMenuActivity::Rest);
		});

		It("prefers a ripe crop to a growing one and to water, and stands beside it", [this]()
		{
			auto Grid = MakeMeadow();
			Grid.ApplyMutation(Middle + FIntPoint(1, 0), FTileMutation().SetType(ETileType::Water));
			auto Ground = FMenuFarmGround{ Grid };
			Ground.Crops.Add(Middle + FIntPoint(0, 2), false);
			const auto Growing = MenuFarmRules::FindView(Ground, Middle);
			TestTrue(TEXT("Waters"), Growing && Growing->Activity == EMenuActivity::Water);

			const auto Ripe = Middle + FIntPoint(0, -4);
			Ground.Crops.Add(Ripe, true);
			const auto View = MenuFarmRules::FindView(Ground, Middle);
			if (!TestTrue(TEXT("Found"), View.IsSet())) return;
			TestTrue(TEXT("Harvests"), View->Activity == EMenuActivity::Harvest);
			TestEq(*this, TEXT("Looks at the crop"), View->Tile + View->Look, Ripe);
		});

		It("does not water in the rain", [this]()
		{
			const auto Grid = MakeMeadow();
			auto Ground = FMenuFarmGround{ Grid };
			Ground.Crops.Add(Middle + FIntPoint(1, 0), false);
			Ground.bRaining = true;
			const auto View = MenuFarmRules::FindView(Ground, Middle);
			TestTrue(TEXT("Rests"), View && View->Activity == EMenuActivity::Rest);
		});

		It("looks towards what the player built", [this]()
		{
			const auto Grid = MakeMeadow(200);
			const auto Player = FIntPoint(100, 100);
			auto Ground = FMenuFarmGround{ Grid };
			for (int32 X = -2; X <= 2; ++X) Ground.Sights.Add(Player + FIntPoint(X, -9));
			const auto View = MenuFarmRules::FindView(Ground, Player);
			if (!TestTrue(TEXT("Found"), View.IsSet())) return;
			TestTrue(TEXT("North"), FVector2D(1.0, 0.0).GetRotated(View->Yaw).Y < -0.8);
		});

		It("looks away from the map's edge", [this]()
		{
			const auto Grid = MakeMeadow(120);
			const auto View = MenuFarmRules::FindView({ Grid }, FIntPoint(5, 60));
			if (!TestTrue(TEXT("Found"), View.IsSet())) return;
			TestTrue(TEXT("Inland"), FVector2D(1.0, 0.0).GetRotated(View->Yaw).X > 0.0);
		});

		It("keeps trees, higher ground and the map's edge out of the way", [this]()
		{
			auto Grid = MakeMeadow();
			TestTrue(TEXT("Open"), MenuFarmRules::IsClear({ Grid }, Middle, 0.0));
			TestFalse(TEXT("Edge"), MenuFarmRules::IsClear({ Grid }, FIntPoint(5, 20), 0.0));

			// The camera stands to the west.
			Occupy(Grid, Middle - FIntPoint(5, 0));
			TestFalse(TEXT("Tree"), MenuFarmRules::IsClear({ Grid }, Middle, 0.0));
			TestTrue(TEXT("Not from the east"), MenuFarmRules::IsClear({ Grid }, Middle, 180.0));

			Grid.ApplyMutation(Middle + FIntPoint(6, 0), FTileMutation().SetHeight(1));
			TestFalse(TEXT("Hill"), MenuFarmRules::IsClear({ Grid }, Middle, 180.0));
		});

		It("keeps the view of the signpost free", [this]()
		{
			// The camera is nine tiles west of the farmer, the signpost on its left, which is north.
			auto Grid = MakeMeadow();
			Occupy(Grid, Middle + FIntPoint(-7, -2));
			TestFalse(TEXT("A tree before the planks"), MenuFarmRules::IsClear({ Grid }, Middle, 0.0));

			auto Behind = MakeMeadow();
			Occupy(Behind, Middle + FIntPoint(-2, -3));
			TestTrue(TEXT("A tree behind them"), MenuFarmRules::IsClear({ Behind }, Middle, 0.0));
		});

		It("lets low cover grow before the signpost and the farmer, but nothing that hides them", [this]()
		{
			using MenuFarmRules::GetCoverLimit;
			// The planks end about 20 cm over the ground, 450 ahead of the camera and to its left.
			const auto AtSign = GetCoverLimit(FVector2D(430.0, -100.0));
			TestTrue(TEXT("Grass before the planks, no reeds"), AtSign && *AtSign > 15.0 && *AtSign < 30.0);
			TestFalse(TEXT("Anything behind them"), GetCoverLimit(FVector2D(700.0, -200.0)).IsSet());
			TestFalse(TEXT("Anything at the far right"), GetCoverLimit(FVector2D(600.0, 200.0)).IsSet());
			const auto AtFarmer = GetCoverLimit(FVector2D(840.0, 120.0));
			TestTrue(TEXT("Shoes may be in the grass"), AtFarmer && *AtFarmer > 25.0 && *AtFarmer < 45.0);
			const auto AtLens = GetCoverLimit(FVector2D(100.0, 30.0));
			TestTrue(TEXT("Nothing tall before the lens"), AtLens && *AtLens < 50.0);

			// In the world: the farmer at the origin seen along +Y, so the camera is at -Y.
			const auto Same = GetCoverLimit(FVector2D(0.0, -60.0), FVector2D::ZeroVector, 90.0);
			TestTrue(TEXT("Right before the farmer"), Same && *Same > 25.0 && *Same < 45.0);
			TestFalse(TEXT("Behind the farmer"), GetCoverLimit(FVector2D(0.0, 200.0), FVector2D::ZeroVector, 90.0).IsSet());
		});

		It("keeps weeds out of the foreground, unless they are everywhere", [this]()
		{
			const auto Grid = MakeMeadow();
			auto Ground = FMenuFarmGround{ Grid };
			for (int32 X = -2; X <= 2; ++X) Ground.Weeds.Add(Middle + FIntPoint(X, 0));
			const auto View = MenuFarmRules::FindView(Ground, Middle);
			if (!TestTrue(TEXT("Found"), View.IsSet())) return;
			TestFalse(TEXT("Not among them"), Ground.Weeds.Contains(View->Tile));
			TestTrue(TEXT("Nothing before the planks"), MenuFarmRules::IsClear(Ground, View->Tile, View->Yaw));

			for (int32 Y = -40; Y <= 40; ++Y)
			{
				for (int32 X = -40; X <= 40; ++X) Ground.Weeds.Add(Middle + FIntPoint(X, Y));
			}
			TestTrue(TEXT("Shown all the same"), MenuFarmRules::FindView(Ground, Middle).IsSet());
		});

		It("keeps giant crops from before the farmer, unless they are everywhere", [this]()
		{
			const auto Grid = MakeMeadow();
			auto Ground = FMenuFarmGround{ Grid };

			// Left of the line from the camera to the farmer, past the signpost: only a tall crop is in the way there.
			for (int32 Y = -1; Y <= 1; ++Y)
			{
				for (int32 X = -1; X <= 1; ++X) Ground.Crops.Add(Middle + FIntPoint(X - 2, Y - 3), true);
			}
			TestTrue(TEXT("Low crops"), MenuFarmRules::IsClear(Ground, Middle, 0.0));
			for (const auto& Pair : Ground.Crops) Ground.Giants.Add(Pair.Key);
			TestFalse(TEXT("A giant"), MenuFarmRules::IsClear(Ground, Middle, 0.0));
			TestTrue(TEXT("The giant behind the camera"), MenuFarmRules::IsClear(Ground, Middle, 90.0) || MenuFarmRules::IsClear(Ground, Middle, 180.0));

			const auto View = MenuFarmRules::FindView(Ground, Middle);
			TestTrue(TEXT("A free view"), View.IsSet() && MenuFarmRules::IsClear(Ground, View->Tile, View->Yaw));

			Ground.Crops.Reset();
			for (int32 Index = 0; Index < Grid.GetLayout().NumTiles(); ++Index) Ground.Giants.Add(Grid.GetLayout().ToTile(Index));
			TestTrue(TEXT("Still a picture"), MenuFarmRules::FindView(Ground, Middle).IsSet());
		});

		It("neither stands on a bridge's banks nor fishes under it", [this]()
		{
			auto Grid = MakeMeadow();
			for (int32 X = 0; X < FieldSide; ++X)
			{
				for (int32 Y = 0; Y < 4; ++Y) Grid.ApplyMutation(FIntPoint(X, Middle.Y + 1 + Y), FTileMutation().SetType(ETileType::Water));
			}
			const FBridgeSite Site{ Middle, FIntPoint(0, 1), 4 };
			auto Ground = FMenuFarmGround{ Grid };
			Ground.Bridges.Append(Site.GetBankTiles());
			Ground.Bridges.Append(Site.GetWaterTiles());
			Ground.Weeds = Ground.Bridges;

			TestFalse(TEXT("On the bank"), MenuFarmRules::CanStand(Ground, Middle));
			const auto View = MenuFarmRules::FindView(Ground, Middle);
			if (!TestTrue(TEXT("Found"), View.IsSet())) return;
			TestFalse(TEXT("Beside the bridge"), Ground.Bridges.Contains(View->Tile));
			TestFalse(TEXT("Not into it"), Ground.Bridges.Contains(View->Tile + View->Look));
			if (View->Activity != EMenuActivity::Shore) return;
			TestFalse(TEXT("Nor the float"), Ground.Bridges.Contains(MenuFarmRules::GetCastTile(Grid, View->Tile, View->Look, View->Yaw)));
		});

		It("shows the bridges it is given, repaired or not", [this]()
		{
			auto* Bridges = NewObject<UBridgeSubsystem>();
			Bridges->Show({ { FIntPoint(3, 4), FIntPoint(1, 0), 2 }, { FIntPoint(9, 4), FIntPoint(0, 1), 3 } }, { FIntPoint(9, 4), FIntPoint(1, 1) });
			TestFalse(TEXT("The first is broken"), Bridges->IsRepaired(0));
			TestTrue(TEXT("The second is repaired"), Bridges->IsRepaired(1));
			TestEq(*this, TEXT("No other"), Bridges->GetRepaired().Num(), 1);
		});

		It("fishes from the bank with the most open water before it", [this]()
		{
			auto Grid = MakeMeadow();
			Grid.ApplyMutation(Middle + FIntPoint(1, 0), FTileMutation().SetType(ETileType::Water));
			TestEq(*this, TEXT("A puddle"), MenuFarmRules::GetCastLength(Grid, Middle, FIntPoint(1, 0)), 1);
			const auto ByPuddle = MenuFarmRules::FindView({ Grid }, Middle);
			TestTrue(TEXT("Rests where no float would show"), ByPuddle && ByPuddle->Activity == EMenuActivity::Rest);
			for (int32 X = 1; X < 8; ++X)
			{
				for (int32 Y = 2; Y < 8; ++Y) Grid.ApplyMutation(Middle + FIntPoint(X, Y), FTileMutation().SetType(ETileType::Water));
			}
			const auto View = MenuFarmRules::FindView({ Grid }, Middle);
			if (!TestTrue(TEXT("Found"), View.IsSet())) return;
			TestTrue(TEXT("Fishes"), View->Activity == EMenuActivity::Shore);
			const auto Cast = MenuFarmRules::GetCastTile(Grid, View->Tile, View->Look, View->Yaw);
			TestTrue(TEXT("The float is on water"), Grid.GetTile(Cast).IsWater());
			TestTrue(TEXT("The float is in sight"), MenuFarmRules::IsFloatSeen(Grid, View->Tile, Cast, View->Yaw));
		});

		It("does not show the map's edge for the sake of what is built there", [this]()
		{
			const auto Grid = MakeMeadow(240);
			auto Ground = FMenuFarmGround{ Grid };
			for (int32 Y = 110; Y < 130; ++Y) Ground.Sights.Add(FIntPoint(8, Y));
			const auto View = MenuFarmRules::FindView(Ground, FIntPoint(20, 120));
			if (!TestTrue(TEXT("Found"), View.IsSet())) return;
			TestTrue(TEXT("Inland"), FVector2D(1.0, 0.0).GetRotated(View->Yaw).X > 0.0);
		});

		It("gives up in a wood", [this]()
		{
			auto Grid = MakeMeadow();
			for (int32 Y = 0; Y < FieldSide; Y += 2)
			{
				for (int32 X = 0; X < FieldSide; X += 2) Occupy(Grid, FIntPoint(X, Y));
			}
			TestFalse(TEXT("No view"), MenuFarmRules::FindView({ Grid }, Middle).IsSet());
		});
	});

	Describe("The horizon", [this]()
	{
		It("goes on from the saved land's border and stays under the land", [this]()
		{
			auto Grid = MakeMeadow(64);
			for (int32 Y = 0; Y < 64; ++Y)
			{
				for (int32 X = 0; X < 64; ++X)
				{
					// Sea along the west, a step up in the east.
					if (X < 8) Grid.ApplyMutation(FIntPoint(X, Y), FTileMutation().SetType(ETileType::Water));
					if (X >= 40) Grid.ApplyMutation(FIntPoint(X, Y), FTileMutation().SetHeight(2));
				}
			}
			const auto& Layout = Grid.GetLayout();
			const auto Focus = FVector2D(Layout.TileCenter(FIntPoint(32, 32)));
			constexpr double Radius = 1000.0;
			FProcMeshSection Ground, Water;
			MenuHorizon::Build(Grid, FIntPoint::ZeroValue, FIntPoint(64, 64), FTileTerrainShape(), FTileTerrainPalette(), Focus, Radius, Ground, Water);

			const auto Bounds = Layout.GetWorldBounds(0);
			TestTrue(TEXT("Far past the map"), Ground.SectionLocalBox.Min.X < Bounds.Min.X - 100000.0 && Ground.SectionLocalBox.Max.Y > Bounds.Max.Y + 100000.0);
			auto bUnder = true;
			for (const auto& Vertex : Ground.ProcVertexBuffer)
			{
				const auto* Tile = Grid.FindTile(Layout.WorldToTile(Vertex.Position));
				if (Tile && !Tile->IsWater() && Vertex.Position.Z >= Layout.Origin.Z + Tile->Height * Layout.LevelHeight) bUnder = false;
				if (Vertex.Position.X > Bounds.Max.X + 1000.0 && Vertex.Position.Z < Layout.Origin.Z + Layout.LevelHeight) bUnder = false;
			}
			TestTrue(TEXT("Under the land, and as high as it at the border"), bUnder);
			TestTrue(TEXT("The sea goes on"), !Water.ProcIndexBuffer.IsEmpty() && Water.SectionLocalBox.Min.X < Bounds.Min.X - 100000.0);
			TestTrue(TEXT("Only in the west"), Water.SectionLocalBox.Max.X < Focus.X);

			auto bHole = true;
			for (int32 Index = 0; Index < Ground.ProcIndexBuffer.Num(); Index += 3)
			{
				auto bInside = true;
				for (int32 Corner = 0; Corner < 3; ++Corner)
				{
					const auto Place = FVector2D(Ground.ProcVertexBuffer[Ground.ProcIndexBuffer[Index + Corner]].Position);
					bInside &= FVector2D::Distance(Place, Focus) < Radius * 0.5;
				}
				if (bInside) bHole = false;
			}
			TestTrue(TEXT("Nothing where the ground is drawn"), bHole);

			// A farm at the corner: past the border the sheet starts at once.
			FProcMeshSection AtCorner, CornerWater;
			const auto Corner = FVector2D(Layout.TileCenter(FIntPoint(62, 62)));
			MenuHorizon::Build(Grid, FIntPoint::ZeroValue, FIntPoint(64, 64), FTileTerrainShape(), FTileTerrainPalette(), Corner, Radius, AtCorner, CornerWater);
			const auto Beyond = FVector2D(Bounds.Max) + FVector2D(100.0, 100.0);
			auto bCovered = false;
			for (int32 Index = 0; Index < AtCorner.ProcIndexBuffer.Num(); Index += 3)
			{
				FBox2D Triangle(ForceInit);
				for (int32 Point = 0; Point < 3; ++Point) Triangle += FVector2D(AtCorner.ProcVertexBuffer[AtCorner.ProcIndexBuffer[Index + Point]].Position);
				bCovered |= Triangle.IsInside(Beyond);
			}
			TestTrue(TEXT("Ground right past the border"), bCovered);
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
