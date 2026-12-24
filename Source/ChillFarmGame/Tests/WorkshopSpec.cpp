// Specs for the workshops in the game (D55): what goes in, what comes out and when, and that a load survives the night
// and a save. The rules under them (Mill, BreadOven, CiderPress, SmokeHouse, DryingRack, WineCellar) have specs of
// their own.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "CraftBook.h"
#include "CropBook.h"
#include "CropSubsystem.h"
#include "CropType.h"
#include "DayCycleSubsystem.h"
#include "FarmerComponent.h"
#include "FarmItems.h"
#include "FarmSaveGame.h"
#include "FarmSaveSubsystem.h"
#include "FishType.h"
#include "ItemRules.h"
#include "PlaceableSubsystem.h"
#include "PlaceableType.h"
#include "PlacedThings.h"
#include "SmokeHouse.h"
#include "TileMutation.h"
#include "TileWorldSubsystem.h"
#include "Workshops.h"

#include "Kismet/GameplayStatics.h"

using namespace TileTestUtils;

namespace WorkshopSpecPrivate
{
	constexpr int32 HourMinutes = 60;
	constexpr int32 WeekMinutes = 7 * 24 * HourMinutes;
	const FIntPoint ShopTile(1, 1);

	const UItemType* WorkshopItem(FName InId) { return UCraftBook::Get().FindItem(InId); }
	FItemKey WorkshopGoods(FName InId) { return FItemKey::OfGoods(WorkshopItem(InId)); }
	const UCropType* Wheat() { return UCropBook::Get().FindCrop(TEXT("Wheat")); }

	FPlacedThing MakeLoaded(FName InShop, FName InGoods, int32 InCount)
	{
		FPlacedThing Thing;
		Thing.Type = Cast<UPlaceableType>(WorkshopItem(InShop));
		Thing.Item = WorkshopItem(InGoods);
		Thing.Waiting = InCount;
		return Thing;
	}

	struct FWorkshopFarm
	{
		UTileWorldSubsystem* Tiles = NewObject<UTileWorldSubsystem>();
		UCropSubsystem* Crops = NewObject<UCropSubsystem>();
		UPlaceableSubsystem* Things = NewObject<UPlaceableSubsystem>();
		UDayCycleSubsystem* Days = NewObject<UDayCycleSubsystem>();
		UFarmSaveSubsystem* Save = NewObject<UFarmSaveSubsystem>();
		UFarmerComponent* Farmer = NewObject<UFarmerComponent>();

		FWorkshopFarm()
		{
			Tiles->SetGrid(MakeGrid({ TEXT("GGG"), TEXT("GGG"), TEXT("GGG") }));
			Crops->BindToTileWorld(*Tiles);
			Things->Bind(*Tiles, Crops, nullptr);
			Days->Bind(*Tiles, *Crops, nullptr, Things, nullptr);
			Save->Bind(*Tiles, *Crops, Days, nullptr, nullptr, Things, nullptr);
		}

		bool Place(FName InId, const FIntPoint& InTile = ShopTile) const
		{
			return Things->Place(InTile, *CastChecked<UPlaceableType>(WorkshopItem(InId)), FTileChangeContext());
		}

		bool Do(EThingVerb InVerb, const FIntPoint& InTile = ShopTile) const
		{
			FText Message;
			for (const auto& Option : PlacedThings::GetOptions(*Things->FindThing(InTile), *Farmer))
			{
				if (Option.Verb == InVerb) return PlacedThings::Do(Option, InTile, *Things, *Farmer, Message);
			}
			return false;
		}

		const FThingOption* FindTap(TArray<FThingOption>& OutOptions) const
		{
			OutOptions = PlacedThings::GetOptions(*Things->FindThing(ShopTile), *Farmer);
			return PlacedThings::FindTapOption(OutOptions);
		}

		int32 Carried(FName InId) const { return Farmer->GetInventory().Count(WorkshopGoods(InId)); }
		void Work(int32 InHours, EWeatherType InWeather = EWeatherType::Clear) const { Things->Work(InHours * HourMinutes, InWeather); }
	};
}


BEGIN_DEFINE_SPEC(FWorkshopSpec, "ChillFarmGame.Farming.Workshops", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FWorkshopSpec)

void FWorkshopSpec::Define()
{
	using namespace WorkshopSpecPrivate;

	Describe("Prices", [this]()
	{
		It("pays more after every step", [this]()
		{
			const auto Price = [](FName InId) { return ItemRules::GetSellPrice(WorkshopGoods(InId)); };
			if (!TestNotNull(TEXT("Wheat"), Wheat())) return;
			TestTrue(TEXT("Flour"), Price(UCraftBook::FlourId) * 2 > Wheat()->SellPrice * 3);
			TestTrue(TEXT("Bread"), Price(UCraftBook::BreadId) > Price(UCraftBook::FlourId) * 2 + Price(UCraftBook::WoodId));
			TestTrue(TEXT("Cider"), Price(UCraftBook::GetCiderId(0)) > Price(UCraftBook::AppleId) * 5);
			for (int32 Weeks = 1; Weeks <= 5; ++Weeks) TestEq(*this, TEXT("Aged"), Price(UCraftBook::GetCiderId(Weeks)), 160 + 16 * Weeks);
			for (const auto& Id : { UCraftBook::HerbsId, UCraftBook::MushroomId }) TestTrue(TEXT("Dried"), Price(UCraftBook::GetDriedId(Id)) > Price(Id));
		});

		It("knows what the raw fish sell for", [this]()
		{
			const auto Inputs = Workshops::GetInputs(EPlaceableKind::SmokeHouse);
			TestEq(*this, TEXT("Crab, chub and trout"), Inputs.Num(), 3);
			for (const auto& Raw : Inputs)
			{
				const auto Id = Raw.Item->GetItemId();
				const int32 RawPrice = ItemRules::GetSellPrice(Raw);
				TestEq(*this, Id.ToString() + TEXT(" at 4 hours"), ItemRules::GetSellPrice(WorkshopGoods(UCraftBook::GetSmokedId(Id, 1))), SmokeHouse::Value(RawPrice, 4));
				TestEq(*this, Id.ToString() + TEXT(" at 12 hours"), ItemRules::GetSellPrice(WorkshopGoods(UCraftBook::GetSmokedId(Id, 2))), SmokeHouse::Value(RawPrice, 12));
			}
		});
	});

	Describe("Mill, oven and press", [this]()
	{
		It("grinds whole sets of three, and takes the worst wheat first", [this]()
		{
			const FWorkshopFarm Farm;
			TestTrue(TEXT("Placed"), Farm.Place(TEXT("Mill")));
			TestFalse(TEXT("Nothing to grind"), Farm.Do(EThingVerb::MakeGoods));
			const auto Good = FItemKey::OfCrop(EItemKind::Produce, Wheat(), EHarvestQuality::Good);
			Farm.Farmer->AddItem(Good, 2);
			Farm.Farmer->AddItem(EItemKind::Produce, Wheat(), 6);
			TestTrue(TEXT("Ground"), Farm.Do(EThingVerb::MakeGoods));
			TestEq(*this, TEXT("Flour"), Farm.Carried(UCraftBook::FlourId), 4);
			TestTrue(TEXT("The two good ones are left"), Farm.Farmer->GetInventory().Count(Good) == 2 && Farm.Farmer->GetInventory().Count(EItemKind::Produce, Wheat()) == 2);
		});

		It("bakes as many loaves as flour and wood allow", [this]()
		{
			const FWorkshopFarm Farm;
			Farm.Place(TEXT("BreadOven"));
			Farm.Farmer->AddItem(WorkshopGoods(UCraftBook::FlourId), 9);
			TestFalse(TEXT("No wood"), Farm.Do(EThingVerb::MakeGoods));
			Farm.Farmer->AddItem(WorkshopGoods(UCraftBook::WoodId), 3);
			TestTrue(TEXT("Baked"), Farm.Do(EThingVerb::MakeGoods));
			TestTrue(TEXT("3 loaves for 6 flour and 3 wood"), Farm.Carried(UCraftBook::BreadId) == 3 && Farm.Carried(UCraftBook::FlourId) == 3 && Farm.Carried(UCraftBook::WoodId) == 0);
		});

		It("fills eight bottles at most", [this]()
		{
			const FWorkshopFarm Farm;
			Farm.Place(TEXT("CiderPress"));
			Farm.Farmer->AddItem(WorkshopGoods(UCraftBook::AppleId), 47);
			TestTrue(TEXT("Pressed"), Farm.Do(EThingVerb::MakeGoods));
			TestTrue(TEXT("8 bottles, 7 apples"), Farm.Carried(UCraftBook::GetCiderId(0)) == 8 && Farm.Carried(UCraftBook::AppleId) == 7);
		});

		It("keeps wheat out of the preserve jar", [this]()
		{
			const FWorkshopFarm Farm;
			Farm.Place(TEXT("PreserveJar"));
			Farm.Farmer->AddItem(EItemKind::Produce, Wheat(), 1);
			TestFalse(TEXT("Not preserved"), Farm.Do(EThingVerb::FillJar));
		});
	});

	Describe("Smokehouse, rack and cask", [this]()
	{
		It("smokes in two steps", [this]()
		{
			auto Thing = MakeLoaded(TEXT("SmokeHouse"), UCraftBook::CrabId, 4);
			auto IsNow = [this, &Thing](const TCHAR* InWhat, FName InId, bool bInFinished)
			{
				const auto Made = Workshops::GetResult(Thing);
				TestTrue(InWhat, Made.Item == WorkshopGoods(InId) && Made.Count == 4 && Made.bFinished == bInFinished);
			};
			Workshops::PassMinutes(Thing, 4 * HourMinutes - 1, false);
			IsNow(TEXT("Raw"), UCraftBook::CrabId, false);
			TestEq(*this, TEXT("One more hour, rounded up"), Workshops::GetHoursLeft(Thing, false), 1);
			Workshops::PassMinutes(Thing, 1, false);
			IsNow(TEXT("Smoked"), UCraftBook::GetSmokedId(UCraftBook::CrabId, 1), false);
			TestEq(*this, TEXT("Eight more"), Workshops::GetHoursLeft(Thing, false), 8);
			Workshops::PassMinutes(Thing, 8 * HourMinutes, false);
			IsNow(TEXT("Rich"), UCraftBook::GetSmokedId(UCraftBook::CrabId, 2), true);
		});

		It("dries slower in the rain, and what is dry stays dry", [this]()
		{
			auto Thing = MakeLoaded(TEXT("DryingRack"), UCraftBook::HerbsId, 3);
			Workshops::PassMinutes(Thing, 8 * HourMinutes, true);
			TestFalse(TEXT("Still damp"), Workshops::GetResult(Thing).bFinished);
			Workshops::PassMinutes(Thing, 1, false);
			TestTrue(TEXT("Dry in the sun"), Workshops::GetResult(Thing).bFinished);
			Workshops::PassMinutes(Thing, 1, true);
			TestTrue(TEXT("Rain does not wet it again"), Workshops::GetResult(Thing).Item == WorkshopGoods(UCraftBook::GetDriedId(UCraftBook::HerbsId)));
		});

		It("ages cider by the week, for five weeks", [this]()
		{
			auto Thing = MakeLoaded(TEXT("CiderCask"), UCraftBook::GetCiderId(0), 6);
			Workshops::PassMinutes(Thing, WeekMinutes - 1, false);
			TestTrue(TEXT("Young"), Workshops::GetResult(Thing).Item == WorkshopGoods(UCraftBook::GetCiderId(0)));
			Workshops::PassMinutes(Thing, 1, false);
			TestTrue(TEXT("One week"), Workshops::GetResult(Thing).Item == WorkshopGoods(UCraftBook::GetCiderId(1)));
			Workshops::PassMinutes(Thing, 20 * WeekMinutes, false);
			const auto Made = Workshops::GetResult(Thing);
			TestTrue(TEXT("Five weeks"), Made.Item == WorkshopGoods(UCraftBook::GetCiderId(5)) && Made.bFinished);
		});

		It("takes one kind at a time, and a tap neither chooses nor takes it too early", [this]()
		{
			const FWorkshopFarm Farm;
			Farm.Place(TEXT("DryingRack"));
			TArray<FThingOption> Options;
			const auto* Tap = Farm.FindTap(Options);
			TestTrue(TEXT("Says what it wants"), Tap && !Tap->bEnabled && !Tap->Description.IsEmpty());

			Farm.Farmer->AddItem(WorkshopGoods(UCraftBook::HerbsId), 12);
			Farm.Farmer->AddItem(WorkshopGoods(UCraftBook::MushroomId), 2);
			TestNull(TEXT("Two kinds: the wheel asks"), Farm.FindTap(Options));
			TestTrue(TEXT("Loaded"), Farm.Do(EThingVerb::LoadGoods));
			TestEq(*this, TEXT("Ten fit"), Farm.Carried(UCraftBook::HerbsId), 2);
			TestFalse(TEXT("Not on top"), Farm.Do(EThingVerb::LoadGoods));
			TestNull(TEXT("Not ready: nothing for a tap"), Farm.FindTap(Options));

			Farm.Work(8);
			Tap = Farm.FindTap(Options);
			TestTrue(TEXT("A tap takes it"), Tap && Tap->Verb == EThingVerb::EmptyWorkshop);
			TestTrue(TEXT("Taken"), Farm.Do(EThingVerb::EmptyWorkshop));
			TestEq(*this, TEXT("Dried"), Farm.Carried(UCraftBook::GetDriedId(UCraftBook::HerbsId)), 10);
			TestTrue(TEXT("Empty"), !Farm.Things->FindThing(ShopTile)->Item && Farm.Things->FindThing(ShopTile)->Waiting == 0);
			TestTrue(TEXT("Works again"), Farm.Do(EThingVerb::LoadGoods));
		});

		It("gives back what is in it", [this]()
		{
			const FWorkshopFarm Farm;
			Farm.Place(TEXT("SmokeHouse"));
			Farm.Farmer->AddItem(WorkshopGoods(UCraftBook::CrabId), 3);
			Farm.Do(EThingVerb::LoadGoods);
			TestTrue(TEXT("Picked up raw"), Farm.Do(EThingVerb::PickUp) && Farm.Carried(UCraftBook::CrabId) == 3 && Farm.Carried(TEXT("SmokeHouse")) == 1);
			Farm.Place(TEXT("SmokeHouse"));
			Farm.Do(EThingVerb::LoadGoods);
			Farm.Work(12);
			TestTrue(TEXT("Picked up smoked"), Farm.Do(EThingVerb::PickUp) && Farm.Carried(UCraftBook::GetSmokedId(UCraftBook::CrabId, 2)) == 3);
		});
	});

	Describe("Churn, shelf and loom", [this]()
	{
		It("sells for more than the milk and wool", [this]()
		{
			const auto Price = [](FName InId) { return ItemRules::GetSellPrice(WorkshopGoods(InId)); };
			TestTrue(TEXT("Butter"), Price(UCraftBook::ButterId) > Price(UCraftBook::MilkId) * 3);
			TestTrue(TEXT("Cloth"), Price(UCraftBook::ClothId) > Price(UCraftBook::WoolId));
			TestTrue(TEXT("Cheese"), Price(UCraftBook::GetCheeseId(1)) > Price(UCraftBook::MilkId) && Price(UCraftBook::GetCheeseId(2)) > Price(UCraftBook::GetCheeseId(1))
				&& Price(UCraftBook::GetCheeseId(3)) > Price(UCraftBook::GetCheeseId(2)));
		});

		It("churns whole sets of three", [this]()
		{
			const FWorkshopFarm Farm;
			Farm.Place(TEXT("ButterChurn"));
			Farm.Farmer->AddItem(WorkshopGoods(UCraftBook::MilkId), 10);
			TestTrue(TEXT("Churned"), Farm.Do(EThingVerb::MakeGoods));
			TestTrue(TEXT("3 butter, 1 milk"), Farm.Carried(UCraftBook::ButterId) == 3 && Farm.Carried(UCraftBook::MilkId) == 1);
		});

		It("ripens cheese for four weeks", [this]()
		{
			constexpr int32 DayMinutes = 24 * HourMinutes;
			auto Thing = MakeLoaded(TEXT("CheeseShelf"), UCraftBook::MilkId, 4);
			TestEq(*this, TEXT("A week to go"), Workshops::GetHoursLeft(Thing, false), 7 * 24);
			Workshops::PassMinutes(Thing, 7 * DayMinutes - 1, false);
			TestTrue(TEXT("Still milk"), Workshops::GetResult(Thing).Item == WorkshopGoods(UCraftBook::MilkId));
			Workshops::PassMinutes(Thing, 1, false);
			TestTrue(TEXT("Young"), Workshops::GetResult(Thing).Item == WorkshopGoods(UCraftBook::GetCheeseId(1)));
			Workshops::PassMinutes(Thing, 7 * DayMinutes, false);
			TestTrue(TEXT("Ripe"), Workshops::GetResult(Thing).Item == WorkshopGoods(UCraftBook::GetCheeseId(2)));
			TestEq(*this, TEXT("Two weeks more"), Workshops::GetHoursLeft(Thing, false), 14 * 24);
			Workshops::PassMinutes(Thing, 14 * DayMinutes, false);
			const auto Made = Workshops::GetResult(Thing);
			TestTrue(TEXT("Old, all four"), Made.bFinished && Made.Count == 4 && Made.Item == WorkshopGoods(UCraftBook::GetCheeseId(3)));
			TestEq(*this, TEXT("Nothing to wait for"), Workshops::GetHoursLeft(Thing, false), 0);
		});

		It("weaves the whole load, and gives the wool back before", [this]()
		{
			const FWorkshopFarm Farm;
			Farm.Place(TEXT("Loom"));
			Farm.Farmer->AddItem(WorkshopGoods(UCraftBook::WoolId), 3);
			TestTrue(TEXT("Loaded"), Farm.Do(EThingVerb::LoadGoods));
			Farm.Work(11);
			TestEq(*this, TEXT("One hour to go"), Workshops::GetHoursLeft(*Farm.Things->FindThing(ShopTile), false), 1);
			TestTrue(TEXT("Picked up too early"), Farm.Do(EThingVerb::PickUp));
			TestTrue(TEXT("All the wool"), Farm.Carried(UCraftBook::WoolId) == 3 && Farm.Carried(UCraftBook::ClothId) == 0);

			Farm.Place(TEXT("Loom"));
			Farm.Do(EThingVerb::LoadGoods);
			Farm.Work(12);
			TestTrue(TEXT("Taken"), Farm.Do(EThingVerb::EmptyWorkshop));
			TestTrue(TEXT("Three cloth"), Farm.Carried(UCraftBook::ClothId) == 3 && Farm.Carried(UCraftBook::WoolId) == 0);
		});
	});

	Describe("The clock", [this]()
	{
		It("works through the night, and a whole day from morning to morning", [this]()
		{
			const FWorkshopFarm Farm;
			Farm.Place(TEXT("CiderCask"));
			Farm.Farmer->AddItem(WorkshopGoods(UCraftBook::GetCiderId(0)), 1);
			Farm.Do(EThingVerb::LoadGoods);
			const auto& Cask = *Farm.Things->FindThing(ShopTile);
			// No clock has run: only the four hours between the end of the day and the morning.
			Farm.Things->PassNight(1, EWeatherType::Clear);
			TestEq(*this, TEXT("Until 6:00"), Cask.MinutesWorked, 4 * HourMinutes);
			// From the morning on, however early the farmer sleeps.
			Farm.Things->PassNight(2, EWeatherType::Clear);
			TestEq(*this, TEXT("A day more"), Cask.MinutesWorked, 28 * HourMinutes);
		});

		It("goes on after a load", [this]()
		{
			const FWorkshopFarm Farm;
			const FIntPoint RackTile(0, 0), CaskTile(2, 2);
			Farm.Place(TEXT("SmokeHouse"));
			Farm.Place(TEXT("DryingRack"), RackTile);
			Farm.Place(TEXT("CiderCask"), CaskTile);
			const auto Fish = FarmItems::GetFish();
			if (!TestFalse(TEXT("Fish"), Fish.IsEmpty())) return;
			Farm.Farmer->AddItem(FItemKey::OfGoods(Fish[0]), 2);
			Farm.Farmer->AddItem(WorkshopGoods(UCraftBook::MushroomId), 5);
			Farm.Farmer->AddItem(WorkshopGoods(UCraftBook::GetCiderId(0)), 3);
			TestTrue(TEXT("Loaded"), Farm.Do(EThingVerb::LoadGoods) && Farm.Do(EThingVerb::LoadGoods, RackTile) && Farm.Do(EThingVerb::LoadGoods, CaskTile));
			Farm.Work(8);

			auto* Save = NewObject<UFarmSaveGame>();
			Farm.Save->Capture(*Save);
			TArray<uint8> Bytes;
			UGameplayStatics::SaveGameToMemory(Save, Bytes);
			const auto* Loaded = Cast<UFarmSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
			if (!TestNotNull(TEXT("Read back"), Loaded)) return;
			const FWorkshopFarm Fresh;
			FString Error;
			if (!TestTrue(TEXT("Applied"), Fresh.Save->Apply(*Loaded, &Error))) AddError(Error);

			for (const auto& Tile : { ShopTile, RackTile, CaskTile })
			{
				const auto* Before = Farm.Things->FindThing(Tile);
				const auto* After = Fresh.Things->FindThing(Tile);
				if (!TestNotNull(TEXT("There"), After)) return;
				TestTrue(TEXT("The same"), After->Item == Before->Item && After->Waiting == Before->Waiting && After->Amount == Before->Amount
					&& After->MinutesWorked == 8 * HourMinutes);
			}
			Fresh.Work(4);
			TestTrue(TEXT("Finished after the load"), Workshops::GetResult(*Fresh.Things->FindThing(ShopTile)).bFinished);
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
