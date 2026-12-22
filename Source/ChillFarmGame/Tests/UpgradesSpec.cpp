// Specs for D57 in the game: better pickaxe, axe, backpack and henhouse, gems in rocks and clay by the water. The
// rules under it (OreHits, GemValue, ClayDig, BackpackUpgrade, BuildingCost) have specs of their own.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "FarmerTestWorld.h"
#include "TileTestUtils.h"

#include "AnimalSubsystem.h"
#include "BuildingCost.h"
#include "CraftBook.h"
#include "FarmActions.h"
#include "FarmSaveGame.h"
#include "FarmStation.h"
#include "GemRocks.h"
#include "GemValue.h"
#include "ItemRules.h"
#include "ItemType.h"
#include "ResourceSubsystem.h"
#include "ResourceType.h"
#include "TileInfo.h"
#include "TileMutation.h"
#include "TileWorldSubsystem.h"
#include "WildSubsystem.h"

using namespace TileTestUtils;

namespace UpgradesSpecPrivate
{
	const FIntPoint RockTile(1, 1);

	FItemKey UpgradeGoods(FName InId) { return FItemKey::OfGoods(UCraftBook::Get().FindItem(InId)); }

	int32 FindRockSeed(bool bInGem)
	{
		int32 Seed = 0;
		while (GemRocks::FindInSeed(Seed).IsSet() != bInGem) ++Seed;
		return Seed;
	}

	FTileGrid MakeGrassGrid(int32 InSize)
	{
		FTileGrid Grid(MakeLayout(InSize, InSize));
		for (int32 Index = 0; Index < Grid.GetLayout().NumTiles(); ++Index) Grid.ApplyMutation(Grid.GetLayout().ToTile(Index), FTileMutation().SetType(ETileType::Grass));
		return Grid;
	}

	void PutRock(const FFarmerTestWorld& InTest, int32 InSeed)
	{
		auto Grid = MakeGrassGrid(3);
		Grid.ApplyMutation(RockTile, FTileMutation().SetFlag(ETileFlags::Occupied, true));
		InTest.World->GetSubsystem<UTileWorldSubsystem>()->SetGrid(MoveTemp(Grid));
		FTileResource Rock;
		Rock.Tile = RockTile;
		auto* Type = NewObject<UResourceTypeData>();
		Type->Id = TEXT("Rock");
		Rock.Type = Type;
		Rock.Seed = InSeed;
		InTest.World->GetSubsystem<UResourceSubsystem>()->SetGeneratedResources({ Rock });
	}

	// Hits until something comes out.
	FFarmActionResult Break(const FFarmerTestWorld& InTest, int32& OutHits)
	{
		FFarmActionResult Result;
		for (OutHits = 1; OutHits <= 20; ++OutHits)
		{
			Result = FarmActions::Execute(*InTest.Farmer, TileFarming::EFarmAction::Mine, RockTile, FFarmToolSlot::MakeTool(EFarmTool::Pickaxe), FIntPoint(1, 0));
			if (Result.Item) break;
		}
		return Result;
	}

	const FStationOption* FindVerb(const TArray<FStationOption>& InOptions, EStationVerb InVerb)
	{
		return InOptions.FindByPredicate([InVerb](const FStationOption& InOption) { return InOption.Verb == InVerb; });
	}
}


BEGIN_DEFINE_SPEC(FUpgradesSpec, "ChillFarmGame.Farmer.Upgrades", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FUpgradesSpec)

void FUpgradesSpec::Define()
{
	using namespace UpgradesSpecPrivate;

	Describe("Tools", [this]()
	{
		It("get better one by one", [this]()
		{
			auto* Farmer = NewObject<UFarmerComponent>();
			Farmer->AddMoney(100000);
			TestTrue(TEXT("Pickaxe"), Farmer->UpgradeTool(EFarmTool::Pickaxe));
			TestTrue(TEXT("Pickaxe again"), Farmer->UpgradeTool(EFarmTool::Pickaxe));
			TestTrue(TEXT("Axe"), Farmer->UpgradeTool(EFarmTool::Axe));
			TestEq(*this, TEXT("Pickaxe level"), Farmer->GetToolLevel(EFarmTool::Pickaxe), 2);
			TestEq(*this, TEXT("Axe level"), Farmer->GetToolLevel(EFarmTool::Axe), 1);
			TestEq(*this, TEXT("The can stays"), Farmer->GetToolLevel(EFarmTool::WateringCan), 0);
			TestEq(*this, TEXT("The hoe stays"), Farmer->GetToolLevel(EFarmTool::Hoe), 0);
			TestFalse(TEXT("The hand cannot"), Farmer->UpgradeTool(EFarmTool::Hand));
		});

		It("and the backpack are kept by a save, and older saves have none", [this]()
		{
			auto* Farmer = NewObject<UFarmerComponent>();
			Farmer->AddMoney(100000);
			Farmer->UpgradeTool(EFarmTool::Pickaxe);
			Farmer->UpgradeTool(EFarmTool::Axe);
			Farmer->UpgradeBackpack();
			FSavedFarmer Saved;
			Farmer->CaptureTo(Saved);

			auto* Loaded = NewObject<UFarmerComponent>();
			Loaded->RestoreFrom(Saved);
			TestEq(*this, TEXT("Pickaxe"), Loaded->GetToolLevel(EFarmTool::Pickaxe), 1);
			TestEq(*this, TEXT("Axe"), Loaded->GetToolLevel(EFarmTool::Axe), 1);
			TestEq(*this, TEXT("Backpack"), Loaded->GetBackpackLevel(), 1);

			Loaded->RestoreFrom(FSavedFarmer());
			TestEq(*this, TEXT("Old save: pickaxe"), Loaded->GetToolLevel(EFarmTool::Pickaxe), 0);
			TestEq(*this, TEXT("Old save: backpack"), Loaded->GetBackpackLevel(), 0);
		});
	});

	Describe("The backpack", [this]()
	{
		It("carries half as much again with every upgrade", [this]()
		{
			auto* Farmer = NewObject<UFarmerComponent>();
			const float Before = Farmer->GetCarryCapacity();
			TestFalse(TEXT("Too poor"), Farmer->UpgradeBackpack());
			TestEq(*this, TEXT("Not for free"), Farmer->GetBackpackLevel(), 0);
			Farmer->AddMoney(100000);
			while (Farmer->UpgradeBackpack()) {}
			TestEq(*this, TEXT("Four levels at most"), Farmer->GetBackpackLevel(), 4);
			TestTrue(TEXT("Three times as much"), FMath::IsNearlyEqual(Farmer->GetCarryCapacity(), Before * 3.f));
			TestEq(*this, TEXT("Nothing more to buy"), Farmer->GetBackpackCost(), 0);
		});

		It("is sold at the workbench", [this]()
		{
			auto* Farmer = NewObject<UFarmerComponent>();
			Farmer->AddMoney(1000);
			const int32 Money = Farmer->GetMoney();
			FStationContext Context;
			Context.Farmer = Farmer;
			const auto Options = FarmStations::GetOptions(EFarmStationKind::Workbench, {}, Context);
			const auto* Option = FindVerb(Options, EStationVerb::UpgradeBackpack);
			if (!TestNotNull(TEXT("Offered"), Option)) return;
			TestTrue(TEXT("Bought"), FarmStations::Do(*Option, Context));
			TestEq(*this, TEXT("500g"), Farmer->GetMoney(), Money - 500);
		});
	});

	Describe("The henhouse", [this]()
	{
		It("grows for gold and wood together, or not at all", [this]()
		{
			FFarmerTestWorld Test;
			FStationContext Context;
			Context.Farmer = Test.Farmer;
			Context.Animals = Test.World->GetSubsystem<UAnimalSubsystem>();
			Context.Animals->Change([](FAnimalYard& InOutYard) { return InOutYard.Build(); });
			Test.Farmer->AddMoney(5000);
			const int32 Money = Test.Farmer->GetMoney();
			const auto Wood = UpgradeGoods(UCraftBook::WoodId);
			const auto Upgrade = [&Context]()
			{
				const auto Options = FarmStations::GetOptions(EFarmStationKind::Henhouse, {}, Context);
				const auto* Option = FindVerb(Options, EStationVerb::UpgradeHenhouse);
				return Option && FarmStations::Do(*Option, Context);
			};

			Test.Farmer->AddItem(Wood, BuildingCost::Wood(1) - 1);
			TestFalse(TEXT("One wood short"), Upgrade());
			TestEq(*this, TEXT("No gold taken"), Test.Farmer->GetMoney(), Money);
			TestEq(*this, TEXT("No wood taken"), Test.Farmer->GetInventory().Count(Wood), BuildingCost::Wood(1) - 1);
			TestEq(*this, TEXT("Four places"), Context.Animals->GetYard().GetPlaces(), 4);

			Test.Farmer->AddItem(Wood, 1);
			TestTrue(TEXT("Built"), Upgrade());
			TestEq(*this, TEXT("Gold"), Test.Farmer->GetMoney(), Money - BuildingCost::Gold(1));
			TestEq(*this, TEXT("Wood"), Test.Farmer->GetInventory().Count(Wood), 0);
			TestEq(*this, TEXT("Eight places"), Context.Animals->GetYard().GetPlaces(), 8);
			for (int32 Hen = 0; Hen < 8; ++Hen) TestTrue(TEXT("A hen fits"), Context.Animals->Change([](FAnimalYard& InOutYard) { return InOutYard.AddHen(1); }));
			TestFalse(TEXT("Full"), Context.Animals->GetYard().HasRoom());
		});

		It("has a biggest size, and none before it is built", [this]()
		{
			FAnimalYard Yard;
			TestFalse(TEXT("Not built"), Yard.Upgrade());
			Yard.Build();
			while (Yard.Upgrade()) {}
			TestEq(*this, TEXT("Tier"), Yard.Tier, FAnimalYard::MaxTier);
			TestEq(*this, TEXT("Places"), Yard.GetPlaces(), 24);
			Yard.Tier = 99;
			TestEq(*this, TEXT("A broken save"), Yard.GetPlaces(), 24);
		});
	});

	Describe("Gems", [this]()
	{
		It("are in one rock of forty, always the same ones", [this]()
		{
			int32 Found = 0;
			int32 Best = 0;
			constexpr int32 Rocks = 40000;
			for (int32 Seed = 0; Seed < Rocks; ++Seed)
			{
				const auto Gem = GemRocks::FindInSeed(Seed);
				if (!Gem.IsSet()) continue;
				++Found;
				Best += Gem->Clarity == GemValue::MaxClarity ? 1 : 0;
				if (Gem->Carats < 1 || Gem->Carats > 3 || Gem->Clarity < 0 || Gem->Clarity > GemValue::MaxClarity) AddError(TEXT("Not a gem"));
			}
			TestTrue(TEXT("About 1000"), Found > 850 && Found < 1150);
			TestTrue(TEXT("Diamonds are rare"), Best > 0 && Best < Found / 10);
		});

		It("sell for what GemValue says", [this]()
		{
			for (int32 Clarity = 0; Clarity <= GemValue::MaxClarity; ++Clarity)
			{
				const auto Item = UpgradeGoods(GemRocks::GetItemId(Clarity));
				if (!TestTrue(TEXT("In the book"), Item.Item != nullptr)) continue;
				TestEq(*this, TEXT("Three carats"), 3 * ItemRules::GetSellPrice(Item), GemValue::Value(3, Clarity));
			}
		});

		It("come out of the rock instead of stone, sooner with a better pickaxe", [this]()
		{
			const int32 Seed = FindRockSeed(true);
			const auto Gem = GemRocks::FindInSeed(Seed).GetValue();
			for (int32 Level = 0; Level <= 2; ++Level)
			{
				FFarmerTestWorld Test;
				PutRock(Test, Seed);
				Test.Farmer->AddMoney(100000);
				for (int32 Bought = 0; Bought < Level; ++Bought) Test.Farmer->UpgradeTool(EFarmTool::Pickaxe);
				int32 Hits = 0;
				const auto Result = Break(Test, Hits);
				TestEq(*this, TEXT("Hits"), Hits, GemRocks::GetHits(Gem, Level));
				TestEq(*this, TEXT("Carats"), Test.Farmer->GetInventory().Count(UpgradeGoods(GemRocks::GetItemId(Gem.Clarity))), Gem.Carats);
				TestEq(*this, TEXT("No stone"), Test.Farmer->GetInventory().Count(UpgradeGoods(UCraftBook::StoneId)), 0);
			}
		});

		It("leave other rocks as they were", [this]()
		{
			FFarmerTestWorld Test;
			PutRock(Test, FindRockSeed(false));
			int32 Hits = 0;
			Break(Test, Hits);
			TestEq(*this, TEXT("Hits"), Hits, 4);
			TestEq(*this, TEXT("Stone"), Test.Farmer->GetInventory().Count(UpgradeGoods(UCraftBook::StoneId)), 5);
		});

		It("show in the tile's description", [this]()
		{
			FFarmerTestWorld Test;
			const int32 Seed = FindRockSeed(true);
			PutRock(Test, Seed);
			const auto& Tile = Test.World->GetSubsystem<UTileWorldSubsystem>()->GetGrid().GetTile(RockTile);
			const auto Text = TileInfo::Describe(Tile, nullptr, Test.World->GetSubsystem<UResourceSubsystem>()->FindResource(RockTile));
			const auto Name = UpgradeGoods(GemRocks::GetItemId(GemRocks::FindInSeed(Seed)->Clarity)).Item->DisplayName.ToString();
			TestTrue(TEXT("Names the gem"), Text.Lines.ContainsByPredicate([&Name](const FText& InLine) { return InLine.ToString().Contains(Name); }));
		});
	});

	Describe("Clay", [this]()
	{
		It("lies beside water, more of it for a better hoe", [this]()
		{
			FFarmerTestWorld Test;
			// A river between sand, like the shores of a real map.
			auto Grid = MakeGrassGrid(41);
			for (int32 Y = 0; Y < 41; ++Y) Grid.ApplyMutation(FIntPoint(28, Y), FTileMutation().SetType(ETileType::Water));
			for (const int32 X : { 27, 29 }) for (int32 Y = 0; Y < 41; ++Y) Grid.ApplyMutation(FIntPoint(X, Y), FTileMutation().SetType(ETileType::Sand));
			auto* Tiles = Test.World->GetSubsystem<UTileWorldSubsystem>();
			Tiles->SetGrid(MoveTemp(Grid));
			auto* Wild = Test.World->GetSubsystem<UWildSubsystem>();
			Wild->StartDay(5, 7, false, FIntPoint(20, 20));

			TArray<FIntPoint> Spots;
			for (const auto& Pair : Wild->GetForage()) if (Pair.Value == EForageKind::Clay) Spots.Add(Pair.Key);
			TestEq(*this, TEXT("Spots"), Spots.Num(), WildRules::ClaySpots);
			for (const auto& Tile : Spots) TestEq(*this, TEXT("On the bank"), FMath::Abs(Tile.X - 28), 1);
			if (Spots.IsEmpty()) return;

			FSavedWild Saved;
			Wild->CaptureTo(Saved);
			Wild->Restore(Saved, 5);
			TestTrue(TEXT("Still there after a load"), Wild->GetForage().Contains(Spots[0]));
			TestEq(*this, TEXT("First hoe"), Wild->FindPick(Spots[0]).Count, 2);
			Test.Farmer->AddMoney(100000);
			Test.Farmer->UpgradeTool(EFarmTool::Hoe);
			const auto Result = FarmActions::Execute(*Test.Farmer, TileFarming::EFarmAction::Pick, Spots[0], FFarmToolSlot::MakeTool(EFarmTool::Hand), FIntPoint(1, 0));
			TestEq(*this, TEXT("Second hoe"), Result.Yield, 4);
			TestEq(*this, TEXT("Carried"), Test.Farmer->GetInventory().Count(UpgradeGoods(UCraftBook::ClayId)), 4);
			TestFalse(TEXT("Gone"), Wild->FindPick(Spots[0]).IsValid());
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
