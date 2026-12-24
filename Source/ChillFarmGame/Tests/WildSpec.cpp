// Specs for the wild in the game (D53): trees that grow back, berries, forage, and the things placed for sap, crabs
// and fruit. The rules under it (TreeRegrowth, BerryRegrowth, Forage, Mushrooms, SapTap, CrabPot, FruitTree) have
// specs of their own.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "CraftBook.h"
#include "CropSubsystem.h"
#include "DayCycleSubsystem.h"
#include "FarmActions.h"
#include "FarmerTestWorld.h"
#include "FarmSaveGame.h"
#include "FarmSaveSubsystem.h"
#include "FruitTree.h"
#include "PlaceableSubsystem.h"
#include "PlacedThings.h"
#include "ResourceSubsystem.h"
#include "ResourceType.h"
#include "TileFarming.h"
#include "TileMutation.h"
#include "TileWorldSubsystem.h"
#include "WildSubsystem.h"

#include "Kismet/GameplayStatics.h"

using namespace TileTestUtils;

namespace WildSpecPrivate
{
	constexpr int32 WildSeed = 7;
	const FIntPoint TreeTile(1, 1);

	FItemKey WildGoods(FName InId) { return FItemKey::OfGoods(UCraftBook::Get().FindItem(InId)); }
	const UPlaceableType& WildThing(FName InId) { return *CastChecked<UPlaceableType>(UCraftBook::Get().FindItem(InId)); }

	FTileChangeContext ByPlayer()
	{
		FTileChangeContext Context;
		Context.Source = ETileMutationSource::Gameplay;
		return Context;
	}

	FTileGrid MakeMeadow(int32 InSize)
	{
		FTileGrid Grid(MakeLayout(InSize, InSize));
		for (int32 Index = 0; Index < Grid.GetLayout().NumTiles(); ++Index) Grid.ApplyMutation(Grid.GetLayout().ToTile(Index), FTileMutation().SetType(ETileType::Grass));
		return Grid;
	}

	// The first seed whose bush bears berries, or bears none.
	int32 FindBushSeed(bool bInBears)
	{
		int32 Seed = 0;
		while (WildRules::BearsBerries(Seed) != bInBears) ++Seed;
		return Seed;
	}

	FTileResource MakeResource(const FIntPoint& InTile, FName InId, int32 InSeed = 0)
	{
		auto* Type = NewObject<UResourceTypeData>();
		Type->Id = InId;
		FTileResource Resource;
		Resource.Tile = InTile;
		Resource.Type = Type;
		Resource.Seed = InSeed;
		return Resource;
	}

	// The land and what a save of it touches, wired like a real world.
	struct FWildLand
	{
		UTileWorldSubsystem* Tiles = NewObject<UTileWorldSubsystem>();
		UCropSubsystem* Crops = NewObject<UCropSubsystem>();
		UResourceSubsystem* Resources = NewObject<UResourceSubsystem>();
		UPlaceableSubsystem* Things = NewObject<UPlaceableSubsystem>();
		UDayCycleSubsystem* Days = NewObject<UDayCycleSubsystem>();
		UWildSubsystem* Wild = NewObject<UWildSubsystem>();
		UFarmSaveSubsystem* Save = NewObject<UFarmSaveSubsystem>();

		explicit FWildLand(FTileGrid InGrid, const TArray<FTileResource>& InResources)
		{
			for (const auto& Resource : InResources) InGrid.ApplyMutation(Resource.Tile, FTileMutation().SetFlag(ETileFlags::Occupied, true));
			Tiles->SetGrid(MoveTemp(InGrid));
			Crops->BindToTileWorld(*Tiles);
			Resources->BindToTileWorld(*Tiles);
			Resources->SetGeneratedResources(InResources);
			Things->Bind(*Tiles, Crops, Resources);
			Days->Bind(*Tiles, *Crops, nullptr, Things, nullptr);
			Wild->Bind(*Tiles, *Resources);
			Save->Bind(*Tiles, *Crops, Days, nullptr, Resources, Things, nullptr, Wild);
		}

		// As the axe does it.
		void Fell(const FIntPoint& InTile) const
		{
			const float Growth = Resources->FindResource(InTile)->Growth;
			Resources->RemoveResource(InTile, ByPlayer());
			Wild->NoteFelled(InTile, Growth);
		}

		void Morning(int32 InDay, TOptional<FIntPoint> InFarmer = {}) const { Wild->StartDay(InDay, WildSeed, false, InFarmer); }

		// The size of what stands there, 0 for nothing.
		float Size(const FIntPoint& InTile) const
		{
			const auto* Resource = Resources->FindResource(InTile);
			return Resource ? Resource->Growth : 0.f;
		}
	};
}


BEGIN_DEFINE_SPEC(FWildSpec, "ChillFarmGame.Resources.Wild", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FWildSpec)

void FWildSpec::Define()
{
	using namespace WildSpecPrivate;

	Describe("A felled tree", [this]()
	{
		It("grows back as a sapling, a young tree and a grown one", [this]()
		{
			const FWildLand Land(MakeMeadow(4), { MakeResource(TreeTile, TEXT("Oak")) });
			Land.Morning(1);
			Land.Fell(TreeTile);
			Land.Morning(3);
			TestEqual(TEXT("A stump on day 3"), Land.Size(TreeTile), 0.f);
			Land.Morning(4);
			TestTrue(TEXT("A sapling after 3 days"), WildRules::IsSapling(Land.Size(TreeTile)) && Land.Size(TreeTile) > 0.f);
			TestTrue(TEXT("It takes its tile"), Land.Tiles->GetGrid().GetTile(TreeTile).HasFlag(ETileFlags::Occupied));
			Land.Morning(11);
			TestTrue(TEXT("Young after 10"), !WildRules::IsSapling(Land.Size(TreeTile)) && Land.Size(TreeTile) < 1.f);
			Land.Morning(22);
			TestEqual(TEXT("Grown after 21"), Land.Size(TreeTile), 1.f);
			TestTrue(TEXT("Nothing left to remember"), Land.Wild->GetFelled().IsEmpty());
		});

		It("stays gone when anything but the farmer cleared it, or as a sapling", [this]()
		{
			const FWildLand Land(MakeMeadow(4), { MakeResource(TreeTile, TEXT("Oak")), MakeResource(FIntPoint(3, 3), TEXT("Oak")) });
			Land.Morning(1);
			Land.Resources->RemoveResource(TreeTile, ByPlayer());
			Land.Fell(FIntPoint(3, 3));
			Land.Morning(4);
			Land.Fell(FIntPoint(3, 3));
			Land.Morning(40);
			TestEqual(TEXT("The henhouse's lot"), Land.Size(TreeTile), 0.f);
			TestEqual(TEXT("The dug out sapling"), Land.Size(FIntPoint(3, 3)), 0.f);
		});

		It("does not come back on used ground, and waits for a farmer in its way", [this]()
		{
			const FIntPoint Field(3, 3);
			const FWildLand Land(MakeMeadow(5), { MakeResource(TreeTile, TEXT("Oak")), MakeResource(Field, TEXT("Oak")) });
			Land.Morning(1);
			Land.Fell(TreeTile);
			Land.Fell(Field);
			Land.Tiles->MutateTile(Field, FTileMutation().SetType(ETileType::Farmland), ByPlayer());
			Land.Morning(5, TreeTile);
			TestEqual(TEXT("Not into the farmer"), Land.Size(TreeTile), 0.f);
			Land.Morning(6);
			TestTrue(TEXT("The next morning"), Land.Size(TreeTile) > 0.f);
			TestTrue(TEXT("Not on the field"), Land.Size(Field) == 0.f && !Land.Wild->GetFelled().Contains(Field));
		});

		It("does not come back close to a building", [this]()
		{
			const FIntPoint Away(3, 3);
			const FWildLand Land(MakeMeadow(5), { MakeResource(TreeTile, TEXT("Oak")), MakeResource(Away, TEXT("Oak")) });
			Land.Resources->AddTreeless({ TreeTile });
			Land.Morning(1);
			Land.Fell(TreeTile);
			Land.Fell(Away);
			Land.Morning(22);
			TestEqual(TEXT("Beside the building"), Land.Size(TreeTile), 0.f);
			TestFalse(TEXT("It is forgotten"), Land.Wild->GetFelled().Contains(TreeTile));
			TestEqual(TEXT("Further away"), Land.Size(Away), 1.f);
		});

		It("is the same after a save and a load", [this]()
		{
			const TArray<FTileResource> Placed = { MakeResource(TreeTile, TEXT("Oak")), MakeResource(FIntPoint(3, 3), TEXT("Oak")) };
			const FWildLand Land(MakeMeadow(4), Placed);
			Land.Morning(1);
			Land.Fell(TreeTile);
			Land.Morning(4);
			Land.Fell(FIntPoint(3, 3));
			Land.Days->RestoreTime(4, 0.f);

			auto* Captured = NewObject<UFarmSaveGame>();
			Land.Save->Capture(*Captured);
			TArray<uint8> Bytes;
			TestTrue(TEXT("Written"), UGameplayStatics::SaveGameToMemory(Captured, Bytes));
			const auto* Loaded = Cast<UFarmSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));

			const FWildLand Fresh(MakeMeadow(4), Placed);
			FString Error;
			TestTrue(TEXT("Applied"), Loaded && Fresh.Save->Apply(*Loaded, &Error));
			TestEqual(TEXT("Still a sapling"), Fresh.Size(TreeTile), Land.Size(TreeTile));
			TestEqual(TEXT("Still a stump"), Fresh.Size(FIntPoint(3, 3)), 0.f);
			Fresh.Morning(7);
			TestTrue(TEXT("Which goes on growing"), Fresh.Size(FIntPoint(3, 3)) > 0.f);
		});

		It("goes on growing back on a changed map, unless something else is there now", [this]()
		{
			const FIntPoint Stump(3, 3), Rock(2, 0);
			const auto Tree = MakeResource(TreeTile, TEXT("Oak")), Other = MakeResource(Stump, TEXT("Oak"));
			const FWildLand Land(MakeMeadow(5), { Tree, Other, MakeResource(Rock, TEXT("Oak")) });
			Land.Morning(1);
			Land.Fell(TreeTile);
			Land.Fell(Rock);
			Land.Morning(4);
			Land.Fell(Stump);
			Land.Days->RestoreTime(4, 0.f);
			auto* Captured = NewObject<UFarmSaveGame>();
			Land.Save->Capture(*Captured);

			// Far from the farm a tile is water now, and one of the trees is a rock.
			auto Changed = MakeMeadow(5);
			Changed.ApplyMutation(FIntPoint(4, 4), FTileMutation().SetType(ETileType::Water));
			const FWildLand Fresh(MoveTemp(Changed), { Tree, Other, MakeResource(Rock, TEXT("Rock")) });
			FFarmLoadReport Report;
			TestTrue(TEXT("Applied"), Fresh.Save->Apply(*Captured, nullptr, &Report));
			TestTrue(TEXT("Another map"), Report.bMigrated);
			TestEqual(TEXT("Still a sapling"), Fresh.Size(TreeTile), Land.Size(TreeTile));
			TestEqual(TEXT("Still a stump"), Fresh.Size(Stump), 0.f);
			TestEqual(TEXT("A whole rock"), Fresh.Size(Rock), 1.f);
			Fresh.Morning(7);
			TestTrue(TEXT("The stump comes up"), Fresh.Size(Stump) > 0.f);
		});

		It("gives wood by its size", [this]()
		{
			FFarmerTestWorld Test;
			auto* Tiles = Test.World->GetSubsystem<UTileWorldSubsystem>();
			auto* Resources = Test.World->GetSubsystem<UResourceSubsystem>();
			auto Grid = MakeMeadow(3);
			Grid.ApplyMutation(TreeTile, FTileMutation().SetFlag(ETileFlags::Occupied, true));
			Tiles->SetGrid(MoveTemp(Grid));
			Resources->SetGeneratedResources({ MakeResource(TreeTile, TEXT("Oak")) });
			Resources->SetGrowth(TreeTile, WildRules::GetSize(ETreeGrowth::Sapling));

			const auto Axe = FFarmToolSlot::MakeTool(EFarmTool::Axe);
			const auto Result = FarmActions::Execute(*Test.Farmer, TileFarming::EFarmAction::Chop, TreeTile, Axe, FIntPoint::ZeroValue);
			TestEq(*this, TEXT("One hit"), Result.HitsLeft, 0);
			TestEq(*this, TEXT("2 wood, not 8"), Result.Yield, 2);
		});
	});

	Describe("A berry bush", [this]()
	{
		It("is full, then bare, then fills again", [this]()
		{
			const FWildLand Land(MakeMeadow(4), { MakeResource(TreeTile, TEXT("Bush"), FindBushSeed(true)), MakeResource(FIntPoint(3, 3), TEXT("Bush"), FindBushSeed(false)) });
			Land.Morning(1);
			TestFalse(TEXT("Not every bush"), Land.Wild->FindPick(FIntPoint(3, 3)).IsValid());
			TestEq(*this, TEXT("Full"), Land.Wild->Pick(TreeTile).Count, 6);
			TestFalse(TEXT("Bare"), Land.Wild->Pick(TreeTile).IsValid());
			TestTrue(TEXT("The bush stays"), Land.Resources->HasResource(TreeTile));
			Land.Morning(3);
			TestEq(*this, TEXT("2 after two days"), Land.Wild->GetBerries(TreeTile), 2);
			Land.Morning(5);
			TestEq(*this, TEXT("Full again"), Land.Wild->GetBerries(TreeTile), 6);
			Land.Morning(90);
			TestEq(*this, TEXT("None in winter"), Land.Wild->GetBerries(TreeTile), 0);
		});

		It("is picked by the bare hand", [this]()
		{
			FFarmerTestWorld Test;
			auto* Tiles = Test.World->GetSubsystem<UTileWorldSubsystem>();
			auto Grid = MakeMeadow(3);
			Grid.ApplyMutation(TreeTile, FTileMutation().SetFlag(ETileFlags::Occupied, true));
			Tiles->SetGrid(MoveTemp(Grid));
			Test.World->GetSubsystem<UResourceSubsystem>()->SetGeneratedResources({ MakeResource(TreeTile, TEXT("Bush"), FindBushSeed(true)) });

			const auto Hand = FFarmToolSlot::MakeTool(EFarmTool::Hand);
			const auto Input = FarmActions::MakeInput(*Test.Farmer, TreeTile, Hand);
			TestEq(*this, TEXT("Hand"), FarmTools::ActionFor(EFarmTool::Hand, Tiles->GetGrid().GetTile(TreeTile), Input), TileFarming::EFarmAction::Pick);
			TestTrue(TEXT("Done"), Test.Farmer->DoFarmAction(TileFarming::EFarmAction::Pick, TreeTile, Hand, FIntPoint(1, 0)).bDone);
			TestEq(*this, TEXT("In the backpack"), Test.Farmer->GetInventory().Count(WildGoods(UCraftBook::BerriesId)), 6);
		});
	});

	Describe("Forage", [this]()
	{
		It("lies around the farmer, the same for the same day, and blocks nothing", [this]()
		{
			const FIntPoint Bed(20, 20);
			const FWildLand Land(MakeMeadow(40), {});
			Land.Morning(5, Bed);
			const auto First = Land.Wild->GetForage();
			TestTrue(TEXT("There is some"), First.Num() >= 6);
			for (const auto& Pair : First)
			{
				TestFalse(TEXT("Its tile is free"), Land.Tiles->GetGrid().GetTile(Pair.Key).HasFlag(ETileFlags::Occupied));
				TestTrue(TEXT("Not at the bed"), (Pair.Key - Bed).SizeSquared() >= FMath::Square(WildRules::ForageMinDistance));
			}
			Land.Morning(6, Bed);
			Land.Morning(5, Bed);
			TestTrue(TEXT("Same day, same places"), Land.Wild->GetForage().OrderIndependentCompareEqual(First));
		});

		It("is gone where it was picked or tilled, also after a load", [this]()
		{
			const FWildLand Land(MakeMeadow(40), {});
			Land.Morning(5, FIntPoint(20, 20));
			TArray<FIntPoint> Spots;
			Land.Wild->GetForage().GetKeys(Spots);
			TestTrue(TEXT("Picked"), Land.Wild->Pick(Spots[0]).IsValid());
			Land.Tiles->MutateTile(Spots[1], FTileMutation().SetType(ETileType::Farmland), ByPlayer());

			FSavedWild Saved;
			Land.Wild->CaptureTo(Saved);
			Land.Wild->Restore(Saved, 5);
			TestEq(*this, TEXT("Two fewer"), Land.Wild->GetForage().Num(), Spots.Num() - 2);
			TestFalse(TEXT("Not these"), Land.Wild->GetForage().Contains(Spots[0]) || Land.Wild->GetForage().Contains(Spots[1]));
		});
	});

	Describe("Placed in the wild", [this]()
	{
		It("a sap tap needs a grown tree beside it and fills every two nights", [this]()
		{
			const FIntPoint Beside(2, 1);
			const FWildLand Land(MakeMeadow(5), { MakeResource(TreeTile, TEXT("Oak")) });
			TestFalse(TEXT("Not in the open"), Land.Things->Place(FIntPoint(4, 4), WildThing(TEXT("SapTap")), ByPlayer()));
			TestTrue(TEXT("Beside the oak"), Land.Things->Place(Beside, WildThing(TEXT("SapTap")), ByPlayer()));
			Land.Things->PassNight(1, EWeatherType::Clear);
			TestEq(*this, TEXT("Nothing yet"), Land.Things->FindThing(Beside)->Amount, 0);
			Land.Things->PassNight(2, EWeatherType::Clear);
			TestEq(*this, TEXT("One litre"), Land.Things->FindThing(Beside)->Amount, 1);
			Land.Resources->SetGrowth(TreeTile, 0.3f);
			for (int32 Night = 3; Night < 8; ++Night) Land.Things->PassNight(Night, EWeatherType::Clear);
			TestEq(*this, TEXT("None from a sapling"), Land.Things->FindThing(Beside)->Amount, 1);
		});

		It("a crab pot needs water and catches one crab for every bait", [this]()
		{
			auto Grid = MakeMeadow(5);
			Grid.ApplyMutation(FIntPoint(0, 1), FTileMutation().SetType(ETileType::Water));
			const FWildLand Land(MoveTemp(Grid), {});
			TestFalse(TEXT("Not inland"), Land.Things->Place(FIntPoint(3, 3), WildThing(TEXT("CrabPot")), ByPlayer()));
			TestTrue(TEXT("On the shore"), Land.Things->Place(TreeTile, WildThing(TEXT("CrabPot")), ByPlayer()));

			FFarmerTestWorld Test;
			Test.Farmer->AddItem(WildGoods(UCraftBook::BerriesId), 2);
			const auto Do = [&Land, &Test](EThingVerb InVerb)
			{
				const auto Options = PlacedThings::GetOptions(*Land.Things->FindThing(TreeTile), *Test.Farmer);
				const auto* Option = Options.FindByPredicate([InVerb](const FThingOption& InOption) { return InOption.Verb == InVerb; });
				FText Message;
				return Option && PlacedThings::Do(*Option, TreeTile, *Land.Things, *Test.Farmer, Message);
			};
			TestFalse(TEXT("Empty"), Do(EThingVerb::TakeGoods));
			TestTrue(TEXT("Baited"), Do(EThingVerb::AddBait));
			for (int32 Night = 1; Night < 5; ++Night) Land.Things->PassNight(Night, EWeatherType::Clear);
			TestTrue(TEXT("Taken"), Do(EThingVerb::TakeGoods));
			TestEq(*this, TEXT("Two crabs"), Test.Farmer->GetInventory().Count(WildGoods(UCraftBook::CrabId)), 2);
			TestEq(*this, TEXT("No berries left"), Test.Farmer->GetInventory().Count(WildGoods(UCraftBook::BerriesId)), 0);
		});

		It("a fruit tree grows for a season and bears in its own", [this]()
		{
			const FWildLand Land(MakeMeadow(3), {});
			Land.Things->Place(TreeTile, WildThing(TEXT("PearTree")), ByPlayer());
			const auto& Tree = *Land.Things->FindThing(TreeTile);
			for (int32 Day = 1; Day <= 28; ++Day) Land.Things->PassNight(Day, EWeatherType::Clear);
			TestTrue(TEXT("Grown, no pears in spring"), PlaceableRules::GetTreeStage(Tree) == 2 && Tree.Amount == 0);
			for (int32 Day = 29; Day <= 40; ++Day) Land.Things->PassNight(Day, EWeatherType::Clear);
			TestEq(*this, TEXT("Full in summer"), Tree.Amount, FruitTree::MaxFruit);

			FFarmInventory Items;
			UPlaceableSubsystem::AddAsItems(Tree, Items);
			TestEq(*this, TEXT("Dug out with its pears"), Items.Count(WildGoods(TEXT("Pear"))), 3);
			for (int32 Day = 57; Day <= 58; ++Day) Land.Things->PassNight(Day, EWeatherType::Clear);
			TestEq(*this, TEXT("They fall in autumn"), Tree.Amount, 0);
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
