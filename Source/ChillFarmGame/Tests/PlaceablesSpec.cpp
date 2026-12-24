// Specs for placed things: where they fit, what they do overnight, what the farmer does with them, and how they
// come back from a save (Docs/CraftingPlan.md, stages 2, 6 and 8 to 14).
// Most need no world: subsystems are created on their own and bound to each other by hand.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "CraftBook.h"
#include "CropSubsystem.h"
#include "CropType.h"
#include "DayCycleSubsystem.h"
#include "FarmActions.h"
#include "FarmerTestWorld.h"
#include "FarmSaveGame.h"
#include "FarmSaveSubsystem.h"
#include "PathWearSubsystem.h"
#include "PlaceableSubsystem.h"
#include "PlacedThings.h"
#include "ResourceSubsystem.h"
#include "ResourceType.h"
#include "TileFarming.h"
#include "TileWorldSubsystem.h"
#include "VillageSubsystem.h"
#include "WeatherSubsystem.h"

#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/ScopeExit.h"

using namespace TileTestUtils;

namespace PlaceablesSpecPrivate
{
	const UPlaceableType& Thing(FName InId) { return *CastChecked<UPlaceableType>(UCraftBook::Get().FindItem(InId)); }
	FItemKey Goods(FName InId) { return FItemKey::OfGoods(UCraftBook::Get().FindItem(InId)); }

	// The placeholder crop: a class default object, so it resolves from its path like a real asset would.
	const UCropType& Carrot() { return *GetDefault<UCropType>(); }

	FTileChangeContext Played()
	{
		FTileChangeContext Context;
		Context.Source = ETileMutationSource::Gameplay;
		return Context;
	}

	// Everything a load touches, wired the way a real world wires it.
	struct FPlacedFarm
	{
		UTileWorldSubsystem* Tiles = NewObject<UTileWorldSubsystem>();
		UCropSubsystem* Crops = NewObject<UCropSubsystem>();
		UResourceSubsystem* Resources = NewObject<UResourceSubsystem>();
		UPlaceableSubsystem* Things = NewObject<UPlaceableSubsystem>();
		UPathWearSubsystem* Wear = NewObject<UPathWearSubsystem>();
		UDayCycleSubsystem* Days = NewObject<UDayCycleSubsystem>();
		UFarmSaveSubsystem* Save = NewObject<UFarmSaveSubsystem>();

		// InTrees: tiles that hold a generated resource.
		explicit FPlacedFarm(FTileGrid InGrid, std::initializer_list<FIntPoint> InTrees = {})
		{
			TArray<FTileResource> Placed;
			for (const auto& Tile : InTrees)
			{
				InGrid.ApplyMutation(Tile, FTileMutation().SetFlag(ETileFlags::Occupied, true));
				auto& Resource = Placed.AddDefaulted_GetRef();
				Resource.Tile = Tile;
				Resource.Type = NewObject<UResourceTypeData>();
			}
			Tiles->SetGrid(MoveTemp(InGrid));
			Crops->BindToTileWorld(*Tiles);
			Resources->BindToTileWorld(*Tiles);
			Resources->SetGeneratedResources(Placed);
			Things->Bind(*Tiles, Crops, Resources);
			Wear->Bind(*Tiles);
			Days->Bind(*Tiles, *Crops, nullptr, Things, Wear);
			Save->Bind(*Tiles, *Crops, Days, nullptr, Resources, Things, Wear);
		}

		bool Place(const FIntPoint& InTile, FName InId) const { return Things->Place(InTile, Thing(InId), Played()); }
		const FTileData& Tile(const FIntPoint& InTile) const { return Tiles->GetGrid().GetTile(InTile); }
		bool IsOccupied(const FIntPoint& InTile) const { return Tile(InTile).HasFlag(ETileFlags::Occupied); }
		int32 Water(const FIntPoint& InTile) const { return Tile(InTile).Water; }
		void SetWater(const FIntPoint& InTile, int32 InLevel) const { Tiles->MutateTile(InTile, FTileMutation().SetWater(static_cast<uint8>(InLevel)), Played()); }

		// Through the serializer, like a file.
		const UFarmSaveGame* Capture() const
		{
			auto* Result = NewObject<UFarmSaveGame>();
			Save->Capture(*Result);
			TArray<uint8> Bytes;
			if (!UGameplayStatics::SaveGameToMemory(Result, Bytes)) return nullptr;
			return Cast<UFarmSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
		}
	};

	FPlacedThing MakeThing(FName InId, int32 InAmount)
	{
		FPlacedThing Result;
		Result.Type = &Thing(InId);
		Result.Amount = InAmount;
		return Result;
	}

	FPlaceableNight MakeNight(EWeatherType InWeather, int32 InFlowers = 0)
	{
		FPlaceableNight Night;
		Night.Weather = InWeather;
		Night.Flowers = InFlowers;
		return Night;
	}

	const FThingOption* FindOption(const TArray<FThingOption>& InOptions, EThingVerb InVerb)
	{
		return InOptions.FindByPredicate([InVerb](const FThingOption& InOption) { return InOption.Verb == InVerb; });
	}
}


BEGIN_DEFINE_SPEC(FPlaceablesSpec, "ChillFarmGame.Farming.Placeables", TileTestUtils::SpecFlags)
	// Does the first choice with this verb at the thing on the tile.
	bool DoVerb(const PlaceablesSpecPrivate::FPlacedFarm& InFarm, const FIntPoint& InTile, UFarmerComponent& InFarmer, EThingVerb InVerb);
END_DEFINE_SPEC(FPlaceablesSpec)

bool FPlaceablesSpec::DoVerb(const PlaceablesSpecPrivate::FPlacedFarm& InFarm, const FIntPoint& InTile, UFarmerComponent& InFarmer, EThingVerb InVerb)
{
	const auto Options = PlacedThings::GetOptions(*InFarm.Things->FindThing(InTile), InFarmer);
	const auto* Option = PlaceablesSpecPrivate::FindOption(Options, InVerb);
	FText Message;
	return Option && PlacedThings::Do(*Option, InTile, *InFarm.Things, InFarmer, Message);
}

void FPlaceablesSpec::Define()
{
	using namespace PlaceablesSpecPrivate;

	Describe("Where a thing fits", [this]()
	{
		It("stands on free land and empty farmland only", [this]()
		{
			const FPlacedFarm Farm(MakeGrid({ TEXT("GDSRWPF"), TEXT("GGGGGGG") }), { FIntPoint(1, 1) });
			for (const int32 X : { 0, 1, 6 }) TestTrue(FString::Printf(TEXT("Column %d"), X), Farm.Things->CanPlace(FIntPoint(X, 0)));
			for (const int32 X : { 4, 5 }) TestFalse(FString::Printf(TEXT("Column %d"), X), Farm.Things->CanPlace(FIntPoint(X, 0)));
			TestFalse(TEXT("Not on a tree"), Farm.Things->CanPlace(FIntPoint(1, 1)));
			TestFalse(TEXT("Not under the farmer"), Farm.Things->CanPlace(FIntPoint(0, 1), FIntPoint(0, 1)));
			TestFalse(TEXT("Not off the map"), Farm.Things->CanPlace(FIntPoint(-1, 0)));

			TestTrue(TEXT("A crop"), Farm.Crops->Plant(FIntPoint(6, 0), Carrot()));
			TestFalse(TEXT("Not on a crop"), Farm.Things->CanPlace(FIntPoint(6, 0)));
		});

		It("takes the tile, turns farmland to dirt, and gives the tile back", [this]()
		{
			const FPlacedFarm Farm(MakeGrid({ TEXT("FG") }));
			TestTrue(TEXT("Placed"), Farm.Place(FIntPoint(0, 0), TEXT("Fence")));
			TestTrue(TEXT("Dirt, occupied"), Farm.Tile(FIntPoint(0, 0)).Type == ETileType::Dirt && Farm.IsOccupied(FIntPoint(0, 0)));
			TestFalse(TEXT("No second one"), Farm.Place(FIntPoint(0, 0), TEXT("Fence")));
			TestFalse(TEXT("No seed under it"), Farm.Crops->Plant(FIntPoint(0, 0), Carrot()));

			TestTrue(TEXT("Removed"), Farm.Things->Remove(FIntPoint(0, 0), Played()).IsSet());
			TestTrue(TEXT("Free again"), !Farm.IsOccupied(FIntPoint(0, 0)) && Farm.Things->CanPlace(FIntPoint(0, 0)));
		});

		It("goes away when its ground does", [this]()
		{
			const FPlacedFarm Farm(MakeGrid({ TEXT("GG") }));
			Farm.Place(FIntPoint(0, 0), TEXT("Fence"));
			Farm.Tiles->MutateTile(FIntPoint(0, 0), FTileMutation().SetType(ETileType::Water), Played());
			TestFalse(TEXT("Gone"), Farm.Things->HasThing(FIntPoint(0, 0)));
		});

		It("joins fences and gates, nothing else", [this]()
		{
			const FPlacedFarm Farm(MakeGrid({ TEXT("GGG"), TEXT("GGG"), TEXT("GGG") }));
			Farm.Place(FIntPoint(1, 1), TEXT("Fence"));
			Farm.Place(FIntPoint(1, 0), TEXT("Fence"));
			Farm.Place(FIntPoint(2, 1), TEXT("Gate"));
			Farm.Place(FIntPoint(0, 1), TEXT("RainBarrel"));
			TestEq(*this, TEXT("North and east"), static_cast<int32>(Farm.Things->GetFenceMask(FIntPoint(1, 1))), 3);
		});
	});

	Describe("The night", [this]()
	{
		It("passes the worked example of the plan", [this]()
		{
			auto Barrel = MakeThing(TEXT("RainBarrel"), 170);
			auto HiveA = MakeThing(TEXT("Beehive"), 9);
			auto HiveB = MakeThing(TEXT("Beehive"), 3);
			auto Jar = MakeThing(TEXT("PreserveJar"), 0);
			Jar.Crop = &Carrot();
			Jar.NightsLeft = 2;
			auto Fire = MakeThing(TEXT("Campfire"), 90);

			auto Pass = [&](EWeatherType InWeather)
			{
				PlaceableRules::PassNight(Barrel, MakeNight(InWeather));
				PlaceableRules::PassNight(HiveA, MakeNight(InWeather, 5));
				PlaceableRules::PassNight(HiveB, MakeNight(InWeather, 2));
				PlaceableRules::PassNight(Jar, MakeNight(InWeather));
				PlaceableRules::PassNight(Fire, MakeNight(InWeather));
			};
			Pass(EWeatherType::Rain);
			TestEq(*this, TEXT("Barrel"), Barrel.Amount, 200);
			TestEq(*this, TEXT("Hive A"), HiveA.Amount, 9);
			TestEq(*this, TEXT("Hive B"), HiveB.Amount, 3);
			TestEq(*this, TEXT("Jar"), Jar.NightsLeft, 1);
			TestEq(*this, TEXT("Fire"), Fire.Amount, 0);

			Pass(EWeatherType::Clear);
			TestEq(*this, TEXT("Barrel"), Barrel.Amount, 200);
			TestEq(*this, TEXT("Hive A"), HiveA.Amount, 10);
			TestEq(*this, TEXT("Hive B"), HiveB.Amount, 4);
			TestTrue(TEXT("Jar"), PlaceableRules::IsJarReady(Jar));
		});

		It("leaves the sprinkled fields wet in the morning", [this]()
		{
			const FPlacedFarm Farm(MakeGrid({ TEXT("FFFF"), TEXT("FGFF"), TEXT("FFFF") }));
			Farm.Place(FIntPoint(1, 1), TEXT("Sprinkler1"));
			Farm.SetWater(FIntPoint(3, 1), 40);
			// Many nights: the level must neither creep up until the crops drown nor sink.
			for (int32 Night = 0; Night < 10; ++Night)
			{
				Farm.Days->StartNextDay();
				for (const auto& Tile : { FIntPoint(1, 0), FIntPoint(0, 1), FIntPoint(2, 1), FIntPoint(1, 2) })
				{
					TestEq(*this, *FString::Printf(TEXT("Night %d, beside it"), Night), Farm.Water(Tile), 40);
				}
				TestEq(*this, TEXT("Not the corner"), Farm.Water(FIntPoint(0, 0)), 0);
			}
			TestEq(*this, TEXT("What was watered by hand dried"), Farm.Water(FIntPoint(3, 1)), 0);
		});

		It("gives a field what its crop wants, and nothing to one that has enough", [this]()
		{
			const FPlacedFarm Farm(MakeGrid({ TEXT("FFF"), TEXT("FGF"), TEXT("FFF") }));
			Farm.Place(FIntPoint(1, 1), TEXT("Sprinkler1"));
			auto* Thirsty = NewObject<UCropType>();
			Thirsty->WaterRange.Min = 60;
			TestTrue(TEXT("Planted"), Farm.Crops->Plant(FIntPoint(1, 0), *Thirsty));
			Farm.SetWater(FIntPoint(0, 1), 75);
			TestEq(*this, TEXT("Three were too dry"), Farm.Things->WaterFields(), 3);
			TestEq(*this, TEXT("The thirsty crop"), Farm.Water(FIntPoint(1, 0)), 60);
			TestEq(*this, TEXT("Wet enough"), Farm.Water(FIntPoint(0, 1)), 75);
			TestEq(*this, TEXT("An empty field"), Farm.Water(FIntPoint(2, 1)), 40);
		});

		It("leaves room for the rain that is coming", [this]()
		{
			const FPlacedFarm Farm(MakeGrid({ TEXT("GF") }));
			Farm.Place(FIntPoint(0, 0), TEXT("Sprinkler1"));
			Farm.SetWater(FIntPoint(1, 0), 25);
			TestEq(*this, TEXT("Rain alone is enough"), Farm.Things->WaterFields(50), 0);
			TestEq(*this, TEXT("Untouched"), Farm.Water(FIntPoint(1, 0)), 25);
			TestEq(*this, TEXT("Light rain is not"), Farm.Things->WaterFields(10), 1);
			TestEq(*this, TEXT("The rest"), Farm.Water(FIntPoint(1, 0)), 30);
		});

		It("does not cost a sprinkled crop its night when the farmer sleeps before the rain", [this]()
		{
			// The new morning would save over the player's slot.
			auto* Autosave = IConsoleManager::Get().FindConsoleVariable(TEXT("CFG.Save.Autosave"));
			if (!TestNotNull(TEXT("The autosave switch"), Autosave)) return;
			const auto SavedAutosave = Autosave->GetBool();
			Autosave->Set(false, ECVF_SetByCode);
			ON_SCOPE_EXIT { Autosave->Set(SavedAutosave, ECVF_SetByCode); };

			FFarmerTestWorld Test;
			auto* Tiles = Test.World->GetSubsystem<UTileWorldSubsystem>();
			auto* Crops = Test.World->GetSubsystem<UCropSubsystem>();
			auto* Things = Test.World->GetSubsystem<UPlaceableSubsystem>();
			auto* Days = Test.World->GetSubsystem<UDayCycleSubsystem>();
			auto* Weather = Test.World->GetSubsystem<UWeatherSubsystem>();
			Tiles->SetGrid(MakeGrid({ TEXT("GFG") }));
			Weather->SetSeed(1);

			// A spring evening before a day whose rain starts late.
			constexpr int32 LastDay = 26;
			int32 Day = 1;
			for (; Day <= LastDay; ++Day)
			{
				Days->RestoreTime(Day, 0.f);
				if (!WeatherRules::IsWet(Weather->GetToday().Type) && Weather->GetTomorrow().RainStart01 > 0.f) break;
			}
			if (!TestTrue(TEXT("Such a day comes"), Day <= LastDay)) return;

			const FIntPoint Field(1, 0);
			TestTrue(TEXT("Sprinkler"), Things->Place(FIntPoint(0, 0), Thing(TEXT("Sprinkler1")), Played()));
			TestTrue(TEXT("Scarecrow"), Things->Place(FIntPoint(2, 0), Thing(TEXT("Scarecrow")), Played()));
			TestTrue(TEXT("Crop"), Crops->Plant(Field, Carrot()));
			Tiles->MutateTile(Field, FTileMutation().SetWater(40), Played());

			Days->StartNextDay();
			TestTrue(TEXT("Room left for the rain"), Tiles->GetGrid().GetTile(Field).Water < 40);
			const auto Before = Crops->FindCrop(Field)->State;
			Days->StartNextDay();
			const auto After = Crops->FindCrop(Field)->State;
			TestTrue(TEXT("It grew without the rain"), After.Stage > Before.Stage || After.DaysInStage > Before.DaysInStage);
		});

		It("counts the growing crops near a hive as flowers", [this]()
		{
			const FPlacedFarm Farm(MakeGrid({ TEXT("GFFFFF") }));
			Farm.Place(FIntPoint(0, 0), TEXT("Beehive"));
			for (int32 X = 1; X <= 3; ++X) Farm.Crops->Plant(FIntPoint(X, 0), Carrot());
			Farm.Crops->Plant(FIntPoint(5, 0), Carrot());
			Farm.Things->PassNight(1, EWeatherType::Clear);
			TestEq(*this, TEXT("3 in reach: 1 honey"), Farm.Things->FindThing(FIntPoint(0, 0))->Amount, 1);
			Farm.Crops->Plant(FIntPoint(4, 0), Carrot());
			Farm.Things->PassNight(1, EWeatherType::Clear);
			TestEq(*this, TEXT("4 in reach: 2 more"), Farm.Things->FindThing(FIntPoint(0, 0))->Amount, 3);
		});

		It("holds back the crops the birds visit", [this]()
		{
			const FPlacedFarm Farm(MakeGrid({ TEXT("FFF") }));
			for (int32 X = 0; X < 3; ++X) Farm.Crops->Plant(FIntPoint(X, 0), Carrot());
			for (int32 X = 0; X < 2; ++X) Farm.SetWater(FIntPoint(X, 0), 40);
			TestEq(*this, TEXT("Only those with water grow"), Farm.Crops->GetGrowingTonight(1).Num(), 2);

			Farm.Crops->GrowOvernight(1, { FIntPoint(0, 0) });
			const auto& Visited = Farm.Crops->FindCrop(FIntPoint(0, 0))->State;
			const auto& Other = Farm.Crops->FindCrop(FIntPoint(1, 0))->State;
			TestTrue(TEXT("One night behind"), Visited.Stage < Other.Stage || Visited.DaysInStage < Other.DaysInStage);
		});

		It("burns a fire by the clock", [this]()
		{
			const FPlacedFarm Farm(MakeGrid({ TEXT("G") }));
			Farm.Place(FIntPoint(0, 0), TEXT("Campfire"));
			Farm.Things->Change(FIntPoint(0, 0), [](FPlacedThing& InOutFire) { InOutFire.Amount = 240; });
			Farm.Things->Burn(239);
			TestTrue(TEXT("Still lit"), PlaceableRules::IsFireLit(*Farm.Things->FindThing(FIntPoint(0, 0))));
			Farm.Things->Burn(1);
			TestFalse(TEXT("Out"), PlaceableRules::IsFireLit(*Farm.Things->FindThing(FIntPoint(0, 0))));
		});
	});

	Describe("The farmer", [this]()
	{
		It("places what is carried and picks it up again", [this]()
		{
			const FPlacedFarm Farm(MakeGrid({ TEXT("GGG") }));
			auto* Farmer = NewObject<UFarmerComponent>();
			TestFalse(TEXT("None carried"), PlacedThings::Place(Thing(TEXT("Fence")), FIntPoint(0, 0), FIntPoint(2, 0), *Farm.Things, *Farmer));
			Farmer->AddItem(Goods(TEXT("Fence")), 1);
			TestFalse(TEXT("Not under the farmer"), PlacedThings::Place(Thing(TEXT("Fence")), FIntPoint(2, 0), FIntPoint(2, 0), *Farm.Things, *Farmer));
			TestTrue(TEXT("Kept"), Farmer->GetInventory().Has(Goods(TEXT("Fence"))));
			TestTrue(TEXT("Placed"), PlacedThings::Place(Thing(TEXT("Fence")), FIntPoint(0, 0), FIntPoint(2, 0), *Farm.Things, *Farmer));
			TestFalse(TEXT("Taken"), Farmer->GetInventory().Has(Goods(TEXT("Fence"))));

			const auto Options = PlacedThings::GetOptions(*Farm.Things->FindThing(FIntPoint(0, 0)), *Farmer);
			TestTrue(TEXT("A tap never picks up"), Options.Num() == 1 && !PlacedThings::FindTapOption(Options));
			TestTrue(TEXT("Picked up"), DoVerb(Farm, FIntPoint(0, 0), *Farmer, EThingVerb::PickUp));
			TestTrue(TEXT("Carried, tile free"), Farmer->GetInventory().Has(Goods(TEXT("Fence"))) && !Farm.IsOccupied(FIntPoint(0, 0)));
		});

		It("draws only as much water as fits and is there", [this]()
		{
			const FPlacedFarm Farm(MakeGrid({ TEXT("G") }));
			Farm.Place(FIntPoint(0, 0), TEXT("RainBarrel"));
			auto* Farmer = NewObject<UFarmerComponent>();
			const int32 Capacity = Farmer->GetCanCapacity();
			auto SetBarrel = [&Farm](int32 InAmount) { Farm.Things->Change(FIntPoint(0, 0), [InAmount](FPlacedThing& InOutBarrel) { InOutBarrel.Amount = InAmount; }); };

			SetBarrel(40);
			TestFalse(TEXT("The can is full"), DoVerb(Farm, FIntPoint(0, 0), *Farmer, EThingVerb::TakeWater));
			Farmer->UseTool(TileFarming::EFarmAction::Water, 15);
			TestTrue(TEXT("Water"), DoVerb(Farm, FIntPoint(0, 0), *Farmer, EThingVerb::TakeWater));
			TestTrue(TEXT("Can full, barrel 25"), Farmer->GetCanWater() == Capacity && Farm.Things->FindThing(FIntPoint(0, 0))->Amount == 25);

			Farmer->UseTool(TileFarming::EFarmAction::Water, 15);
			SetBarrel(10);
			TestTrue(TEXT("Water"), DoVerb(Farm, FIntPoint(0, 0), *Farmer, EThingVerb::TakeWater));
			TestTrue(TEXT("Can 5 short, barrel 0"), Farmer->GetCanWater() == Capacity - 5 && Farm.Things->FindThing(FIntPoint(0, 0))->Amount == 0);
		});

		It("makes preserves out of a carrot", [this]()
		{
			const FPlacedFarm Farm(MakeGrid({ TEXT("G") }));
			const FIntPoint Tile(0, 0);
			Farm.Place(Tile, TEXT("PreserveJar"));
			auto* Farmer = NewObject<UFarmerComponent>();
			Farmer->AddItem(EItemKind::Produce, &Carrot(), 1);
			TestTrue(TEXT("Filled"), DoVerb(Farm, Tile, *Farmer, EThingVerb::FillJar));
			TestFalse(TEXT("The carrot is in it"), Farmer->GetInventory().Has(EItemKind::Produce, &Carrot()));
			for (int32 Night = 0; Night < 3; ++Night)
			{
				TestFalse(TEXT("Not ready"), DoVerb(Farm, Tile, *Farmer, EThingVerb::TakePreserves));
				Farm.Things->PassNight(1, EWeatherType::Clear);
			}
			TestTrue(TEXT("Ready"), DoVerb(Farm, Tile, *Farmer, EThingVerb::TakePreserves));
			TestEq(*this, TEXT("Preserves"), Farmer->GetInventory().Count(EItemKind::Preserves, &Carrot()), 1);
			TestNull(TEXT("Empty again"), Farm.Things->FindThing(Tile)->Crop.Get());
		});

		It("takes honey, and gets it back with the hive", [this]()
		{
			const FPlacedFarm Farm(MakeGrid({ TEXT("G") }));
			const FIntPoint Tile(0, 0);
			Farm.Place(Tile, TEXT("Beehive"));
			auto* Farmer = NewObject<UFarmerComponent>();
			TestFalse(TEXT("None yet"), DoVerb(Farm, Tile, *Farmer, EThingVerb::TakeHoney));
			auto SetHoney = [&Farm, &Tile]() { Farm.Things->Change(Tile, [](FPlacedThing& InOutHive) { InOutHive.Amount = 4; }); };
			SetHoney();
			TestTrue(TEXT("Taken"), DoVerb(Farm, Tile, *Farmer, EThingVerb::TakeHoney));
			TestTrue(TEXT("4 honey, hive empty"), Farmer->GetInventory().Count(Goods(UCraftBook::HoneyId)) == 4 && Farm.Things->FindThing(Tile)->Amount == 0);
			SetHoney();
			TestTrue(TEXT("Picked up"), DoVerb(Farm, Tile, *Farmer, EThingVerb::PickUp));
			TestTrue(TEXT("8 honey and a hive"), Farmer->GetInventory().Count(Goods(UCraftBook::HoneyId)) == 8 && Farmer->GetInventory().Has(Goods(TEXT("Beehive"))));
		});

		It("feeds the fire and cooks on it", [this]()
		{
			const FPlacedFarm Farm(MakeGrid({ TEXT("G") }));
			const FIntPoint Tile(0, 0);
			Farm.Place(Tile, TEXT("Campfire"));
			FFarmerTestWorld Test;
			Test.Farmer->AddItem(Goods(UCraftBook::WoodId), 10);
			Test.Farmer->AddItem(EItemKind::Produce, &Carrot(), 7);
			Test.Farmer->ChangeEnergy(-Test.Farmer->GetMaxEnergy());

			TestFalse(TEXT("No cooking without a fire"), DoVerb(Farm, Tile, *Test.Farmer, EThingVerb::Cook));
			TestTrue(TEXT("One wood"), DoVerb(Farm, Tile, *Test.Farmer, EThingVerb::AddWood));
			TestTrue(TEXT("Filled up"), DoVerb(Farm, Tile, *Test.Farmer, EThingVerb::FillFire));
			TestEq(*this, TEXT("8 wood fill it"), Test.Farmer->GetInventory().Count(Goods(UCraftBook::WoodId)), 2);
			TestFalse(TEXT("No more fits"), DoVerb(Farm, Tile, *Test.Farmer, EThingVerb::AddWood));
			TestTrue(TEXT("Cooked"), DoVerb(Farm, Tile, *Test.Farmer, EThingVerb::Cook));
			TestEq(*this, TEXT("5 eaten"), Test.Farmer->GetInventory().Count(EItemKind::Produce, &Carrot()), 2);
			TestEqual(TEXT("100 energy"), Test.Farmer->GetEnergy(), FMath::Min(100.f, Test.Farmer->GetMaxEnergy()));
		});

		It("fells a tree with the axe, in four hits on the same one", [this]()
		{
			FFarmerTestWorld Test;
			auto* Tiles = Test.World->GetSubsystem<UTileWorldSubsystem>();
			auto* Resources = Test.World->GetSubsystem<UResourceSubsystem>();
			auto Grid = MakeGrid({ TEXT("GGG") });
			auto* Oak = NewObject<UResourceTypeData>();
			Oak->Id = TEXT("Oak");
			TArray<FTileResource> Trees;
			for (int32 X = 0; X < 2; ++X)
			{
				Grid.ApplyMutation(FIntPoint(X, 0), FTileMutation().SetFlag(ETileFlags::Occupied, true));
				auto& Tree = Trees.AddDefaulted_GetRef();
				Tree.Tile = FIntPoint(X, 0);
				Tree.Type = Oak;
			}
			Tiles->SetGrid(MoveTemp(Grid));
			Resources->SetGeneratedResources(Trees);

			const auto Axe = FFarmToolSlot::MakeTool(EFarmTool::Axe);
			auto Chop = [&Test, &Axe](int32 InX) { return FarmActions::Execute(*Test.Farmer, TileFarming::EFarmAction::Chop, FIntPoint(InX, 0), Axe, FIntPoint::ZeroValue); };
			TestFalse(TEXT("No tree there"), Chop(2).bDone);
			TestEq(*this, TEXT("3 left"), Chop(0).HitsLeft, 3);
			TestEq(*this, TEXT("3 left"), Chop(1).HitsLeft, 3);
			TestEq(*this, TEXT("Starts over"), Chop(0).HitsLeft, 3);
			Chop(0);
			Chop(0);
			const auto Last = Chop(0);
			TestTrue(TEXT("8 wood"), Last.bDone && Last.Yield == 8 && Test.Farmer->GetInventory().Count(Goods(UCraftBook::WoodId)) == 8);
			TestFalse(TEXT("The tile is free"), Resources->HasResource(FIntPoint(0, 0)) || Tiles->GetGrid().GetTile(FIntPoint(0, 0)).HasFlag(ETileFlags::Occupied));
		});
	});

	Describe("A village", [this]()
	{
		const auto MakeMeadow = []()
		{
			FTileGrid Grid(MakeLayout(40, 40));
			for (int32 Index = 0; Index < Grid.GetLayout().NumTiles(); ++Index)
			{
				Grid.ApplyMutation(Grid.GetLayout().ToTile(Index), FTileMutation().SetType(ETileType::Grass).SetBiome(EBiomeType::Plains));
			}
			return Grid;
		};
		const auto BuildWell = [](const FPlacedFarm& InFarm, const FIntPoint& InWell)
		{
			auto* Villages = NewObject<UVillageSubsystem>();
			Villages->BindToTileWorld(*InFarm.Tiles);
			Villages->BuildPlan(InFarm.Tiles->GetGrid(), { InWell }, 1);
			InFarm.Save->SetVillages(Villages);
			return Villages;
		};

		It("keeps its buildings, doors and well free of things", [this, MakeMeadow, BuildWell]()
		{
			const FIntPoint Well(20, 20);
			const FPlacedFarm Farm(MakeMeadow(), { Well });
			const auto* Villages = BuildWell(Farm, Well);
			TestTrue(TEXT("A well stands there"), Villages->FindBuilding(Well) != nullptr);
			for (const auto& Tile : Farm.Resources->GetKeepClear()) TestFalse(TEXT("Kept clear"), Farm.Things->CanPlace(Tile));
			TestTrue(TEXT("Free land"), Farm.Things->CanPlace(FIntPoint(1, 1)));

			// The well's tile is Occupied, like that of a tree a load puts back.
			TestFalse(TEXT("No tree grows in the well"), Farm.Resources->RestoreGenerated(Well));
		});

		It("gives back a saved thing that would stand in a building now", [this, MakeMeadow, BuildWell]()
		{
			const FIntPoint Well(20, 20);
			const FPlacedFarm Played(MakeMeadow());
			Played.Place(Well, TEXT("Beehive"));
			Played.Place(FIntPoint(1, 1), TEXT("RainBarrel"));
			Played.Things->Change(Well, [](FPlacedThing& InOutThing) { InOutThing.Amount = 3; });
			const auto* Save = Played.Capture();

			const FPlacedFarm Fresh(MakeMeadow());
			BuildWell(Fresh, Well);
			FFarmLoadReport Report;
			TestTrue(TEXT("Applied"), Fresh.Save->Apply(*Save, nullptr, &Report));
			TestFalse(TEXT("The same map"), Report.bMigrated);
			TestTrue(TEXT("Only the well"), !Fresh.Things->HasThing(Well) && Fresh.IsOccupied(Well));
			TestTrue(TEXT("The barrel stands"), Fresh.Things->HasThing(FIntPoint(1, 1)));
			TestEq(*this, TEXT("One given back"), Report.ThingsReturned, 1);
			TestTrue(TEXT("With its honey"), Report.ReturnedSeeds.Has(Goods(TEXT("Beehive"))) && Report.ReturnedSeeds.Count(Goods(UCraftBook::HoneyId)) == 3);
		});
	});

	Describe("Worn paths", [this]()
	{
		It("wear only grass and end when it is tilled or built on", [this]()
		{
			const FPlacedFarm Farm(MakeGrid({ TEXT("GGD") }));
			for (int32 Pass = 0; Pass < 20; ++Pass) for (int32 X = 0; X < 3; ++X) Farm.Wear->Step(FIntPoint(X, 0));
			const auto& Wear = Farm.Wear->GetWear();
			TestTrue(TEXT("Grass"), Wear.IsTrodden(FIntPoint(0, 0)) && Wear.IsTrodden(FIntPoint(1, 0)));
			TestEq(*this, TEXT("Not dirt"), Wear.Get(FIntPoint(2, 0)), 0);
			Farm.Place(FIntPoint(0, 0), TEXT("Fence"));
			Farm.Tiles->MutateTile(FIntPoint(1, 0), FTileMutation().SetType(ETileType::Farmland), Played());
			TestTrue(TEXT("Both gone"), Wear.GetAll().IsEmpty());
		});
	});

	Describe("A save", [this]()
	{
		It("brings every thing back with what is in it, and the paths", [this]()
		{
			const auto Grid = MakeGrid({ TEXT("GGGF"), TEXT("GGGG") });
			const FPlacedFarm Farm(Grid);
			Farm.Place(FIntPoint(0, 0), TEXT("RainBarrel"));
			Farm.Place(FIntPoint(3, 0), TEXT("PreserveJar"));
			Farm.Things->Change(FIntPoint(0, 0), [](FPlacedThing& InOutThing) { InOutThing.Amount = 120; });
			Farm.Things->Change(FIntPoint(3, 0), [](FPlacedThing& InOutThing) { InOutThing.Crop = &Carrot(); InOutThing.NightsLeft = 2; });
			Farm.Wear->Step(FIntPoint(1, 1));
			const auto* Save = Farm.Capture();
			if (!TestNotNull(TEXT("Save"), Save)) return;

			const FPlacedFarm Loaded(Grid);
			TestTrue(TEXT("Applied"), Loaded.Save->Apply(*Save));
			const auto* Barrel = Loaded.Things->FindThing(FIntPoint(0, 0));
			const auto* Jar = Loaded.Things->FindThing(FIntPoint(3, 0));
			TestTrue(TEXT("Barrel"), Barrel && Barrel->Type == &Thing(TEXT("RainBarrel")) && Barrel->Amount == 120);
			TestTrue(TEXT("Jar"), Jar && Jar->Crop == &Carrot() && Jar->NightsLeft == 2);
			TestTrue(TEXT("Dirt under the jar"), Loaded.Tile(FIntPoint(3, 0)).Type == ETileType::Dirt && Loaded.IsOccupied(FIntPoint(3, 0)));
			TestEq(*this, TEXT("Wear"), Loaded.Wear->GetWear().Get(FIntPoint(1, 1)), 1);
		});

		It("does not bring the cleared tree back under a thing", [this]()
		{
			const auto Grid = MakeGrid({ TEXT("GG") });
			const FIntPoint Tree(0, 0);
			const FPlacedFarm Farm(Grid, { Tree });
			Farm.Resources->RemoveResource(Tree, Played());
			TestTrue(TEXT("Placed"), Farm.Place(Tree, TEXT("RainBarrel")));
			const auto* Save = Farm.Capture();

			const FPlacedFarm Loaded(Grid, { Tree });
			Loaded.Save->Apply(*Save);
			TestTrue(TEXT("The barrel"), Loaded.Things->HasThing(Tree) && Loaded.IsOccupied(Tree));
			TestFalse(TEXT("Not the tree"), Loaded.Resources->HasResource(Tree));

			// Also in the middle of play.
			Farm.Things->Remove(Tree, Played());
			Farm.Save->Apply(*Save);
			TestTrue(TEXT("The same here"), Farm.Things->HasThing(Tree) && !Farm.Resources->HasResource(Tree));
		});

		It("puts back a tree cleared after the save, and takes away what was placed after it", [this]()
		{
			const FIntPoint Tree(0, 0);
			const FPlacedFarm Farm(MakeGrid({ TEXT("GG") }), { Tree });
			const auto* Save = Farm.Capture();
			Farm.Resources->RemoveResource(Tree, Played());
			Farm.Place(FIntPoint(1, 0), TEXT("Fence"));
			Farm.Save->Apply(*Save);
			TestTrue(TEXT("The tree stands"), Farm.Resources->HasResource(Tree) && Farm.IsOccupied(Tree));
			TestFalse(TEXT("No fence"), Farm.Things->HasThing(FIntPoint(1, 0)) || Farm.IsOccupied(FIntPoint(1, 0)));
		});

		It("frees the tile of a thing whose type is gone", [this]()
		{
			const auto Grid = MakeGrid({ TEXT("GG") });
			const FPlacedFarm Farm(Grid);
			Farm.Place(FIntPoint(0, 0), TEXT("Fence"));
			auto* Save = NewObject<UFarmSaveGame>();
			Farm.Save->Capture(*Save);
			Save->Placeables[0].Type = FSoftObjectPath();

			const FPlacedFarm Loaded(Grid);
			Loaded.Save->Apply(*Save);
			TestFalse(TEXT("Nothing holds the tile"), Loaded.Things->HasThing(FIntPoint(0, 0)) || Loaded.IsOccupied(FIntPoint(0, 0)));
		});

		It("carries things to a changed map, or gives them back", [this]()
		{
			const FPlacedFarm Farm(MakeGrid({ TEXT("GGG") }));
			Farm.Place(FIntPoint(0, 0), TEXT("Beehive"));
			Farm.Place(FIntPoint(1, 0), TEXT("RainBarrel"));
			Farm.Things->Change(FIntPoint(0, 0), [](FPlacedThing& InOutThing) { InOutThing.Amount = 3; });
			Farm.Things->Change(FIntPoint(1, 0), [](FPlacedThing& InOutThing) { InOutThing.Amount = 50; });
			auto* Save = NewObject<UFarmSaveGame>();
			Farm.Save->Capture(*Save);
			Save->GenerationVersion = 0;

			const FPlacedFarm Changed(MakeGrid({ TEXT("WDG") }));
			FFarmLoadReport Report;
			TestTrue(TEXT("Applied"), Changed.Save->Apply(*Save, nullptr, &Report));
			const auto* Barrel = Changed.Things->FindThing(FIntPoint(1, 0));
			TestTrue(TEXT("The barrel fits"), Barrel && Barrel->Amount == 50 && Changed.IsOccupied(FIntPoint(1, 0)));
			TestFalse(TEXT("The hive would stand in water"), Changed.Things->HasThing(FIntPoint(0, 0)));
			TestEq(*this, TEXT("One given back"), Report.ThingsReturned, 1);
			TestTrue(TEXT("With its honey"), Report.ReturnedSeeds.Has(Goods(TEXT("Beehive"))) && Report.ReturnedSeeds.Count(Goods(UCraftBook::HoneyId)) == 3);
		});

		It("puts a thing back on a changed map where its tree was cleared, or where a tree grows now", [this]()
		{
			const FIntPoint Cleared(0, 0), Open(1, 0);
			const FPlacedFarm Farm(MakeGrid({ TEXT("GGG") }), { Cleared });
			Farm.Resources->RemoveResource(Cleared, Played());
			TestTrue(TEXT("Placed"), Farm.Place(Cleared, TEXT("Beehive")) && Farm.Place(Open, TEXT("RainBarrel")));

			const FPlacedFarm Changed(MakeGrid({ TEXT("GGW") }), { Cleared, Open });
			FFarmLoadReport Report;
			TestTrue(TEXT("Applied"), Changed.Save->Apply(*Farm.Capture(), nullptr, &Report));
			TestTrue(TEXT("Another map"), Report.bMigrated);
			TestEq(*this, TEXT("Nothing given back"), Report.ThingsReturned, 0);
			TestTrue(TEXT("Both stand"), Changed.Things->HasThing(Cleared) && Changed.Things->HasThing(Open));
			TestTrue(TEXT("On their tiles"), Changed.IsOccupied(Cleared) && Changed.IsOccupied(Open));
			TestFalse(TEXT("Without the trees"), Changed.Resources->HasResource(Cleared) || Changed.Resources->HasResource(Open));
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
