// The animals in a world: the night's order, the save, the henhouse's choices and where the hens walk.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "FarmerTestWorld.h"
#include "TileTestUtils.h"

#include "AnimalSubsystem.h"
#include "AnimalWalk.h"
#include "StationLot.h"
#include "StationPlaces.h"
#include "Kismet/GameplayStatics.h"
#include "CraftBook.h"
#include "CropSubsystem.h"
#include "DayCycleSubsystem.h"
#include "FarmItems.h"
#include "FarmSaveGame.h"
#include "FarmSaveSubsystem.h"
#include "FarmStation.h"
#include "HenhouseStation.h"
#include "ItemType.h"
#include "PlaceableSubsystem.h"
#include "PlaceableType.h"
#include "ShippingSubsystem.h"
#include "TileWorldSubsystem.h"

using namespace TileTestUtils;

namespace FarmAnimalsSpecPrivate
{
	const FStationOption* FindOption(const TArray<FStationOption>& InOptions, EStationVerb InVerb)
	{
		return InOptions.FindByPredicate([InVerb](const FStationOption& InOption) { return InOption.Verb == InVerb; });
	}

	// Does the henhouse's choice, if it is offered and enabled.
	bool Use(const FStationContext& InContext, EStationVerb InVerb)
	{
		const auto Options = FarmStations::GetOptions(EFarmStationKind::Henhouse, {}, InContext);
		const auto* Option = FindOption(Options, InVerb);
		return Option && FarmStations::Do(*Option, InContext);
	}

	FStationContext MakeContext(const FFarmerTestWorld& InTest)
	{
		FStationContext Context;
		Context.Farmer = InTest.Farmer;
		Context.Shipping = InTest.World->GetSubsystem<UShippingSubsystem>();
		Context.Animals = InTest.World->GetSubsystem<UAnimalSubsystem>();
		return Context;
	}
}

BEGIN_DEFINE_SPEC(FFarmAnimalsSpec, "ChillFarmGame.Farming.FarmAnimals", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FFarmAnimalsSpec)

void FFarmAnimalsSpec::Define()
{
	using namespace FarmAnimalsSpecPrivate;

	Describe("The night", [this]()
	{
		It("has the eggs ready before the payout and the morning", [this]()
		{
			auto* Tiles = NewObject<UTileWorldSubsystem>();
			Tiles->SetGrid(MakeGrid({ TEXT("G") }));
			auto* Crops = NewObject<UCropSubsystem>();
			Crops->BindToTileWorld(*Tiles);
			auto* Animals = NewObject<UAnimalSubsystem>();
			auto* Days = NewObject<UDayCycleSubsystem>();
			Days->Bind(*Tiles, *Crops, nullptr, nullptr, nullptr, Animals);
			Animals->Change([](FAnimalYard& InOutYard)
			{
				InOutYard.Build();
				InOutYard.AddFeed(1);
				return InOutYard.AddHen(1);
			});

			int32 EggsAtNight = INDEX_NONE;
			Days->OnNight.AddLambda([&EggsAtNight, Animals](int32) { EggsAtNight = Animals->GetYard().Eggs; });
			Days->StartNextDay();
			TestEq(*this, TEXT("Eggs when OnNight runs"), EggsAtNight, 1);
			TestEq(*this, TEXT("Laid"), Animals->GetLastNight().Laid, 1);
		});
	});

	Describe("Saving", [this]()
	{
		It("keeps the whole yard, and an older save empties it", [this]()
		{
			FFarmerTestWorld Test;
			Test.World->GetSubsystem<UTileWorldSubsystem>()->SetGrid(MakeGrid({ TEXT("GG") }));
			auto* Animals = Test.World->GetSubsystem<UAnimalSubsystem>();
			auto* Save = Test.World->GetSubsystem<UFarmSaveSubsystem>();
			Animals->Change([](FAnimalYard& InOutYard)
			{
				InOutYard.Build();
				InOutYard.AddHen(3);
				InOutYard.AddFeed(7);
				InOutYard.AddIncubator();
				InOutYard.PlaceEgg(EIncubatorEgg::Chicken, 3);
				InOutYard.Eggs = 2;
				return InOutYard.PetDog(3);
			});

			auto* Saved = NewObject<UFarmSaveGame>();
			Save->Capture(*Saved);
			Animals->Restore(FAnimalYard());
			FString Error;
			if (!TestTrue(TEXT("Loaded"), Save->Apply(*Saved, &Error))) AddError(Error);

			const auto& Yard = Animals->GetYard();
			TestTrue(TEXT("Built"), Yard.bBuilt);
			TestEq(*this, TEXT("Hens"), Yard.Hens.Num(), 1);
			TestEq(*this, TEXT("Feed"), Yard.Feed, 7);
			TestEq(*this, TEXT("Eggs"), Yard.Eggs, 2);
			TestTrue(TEXT("Incubator"), Yard.bHasIncubator && Yard.bEggInIncubator && Yard.IncubatorDay == 3);
			TestEq(*this, TEXT("Dog"), Yard.GetDogAffection(3), 5);

			Saved->Yard = FAnimalYard();
			Save->Apply(*Saved);
			TestFalse(TEXT("Nothing left of the newer farm"), Animals->GetYard().bBuilt);
		});

		It("saves where the stations stand, and a load during play moves none", [this]()
		{
			FFarmerTestWorld Test;
			Test.World->GetSubsystem<UTileWorldSubsystem>()->SetGrid(MakeGrid({ TEXT("GGG"), TEXT("GGG") }));
			auto* Save = Test.World->GetSubsystem<UFarmSaveSubsystem>();
			auto* Places = Test.World->GetSubsystem<UStationPlaces>();
			Places->Set(EFarmStationKind::Bed, FIntPoint(1, 0));

			auto* Saved = NewObject<UFarmSaveGame>();
			Save->Capture(*Saved);
			TArray<uint8> Bytes;
			UGameplayStatics::SaveGameToMemory(Saved, Bytes);
			const auto* Read = Cast<UFarmSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
			if (!TestNotNull(TEXT("Read back"), Read)) return;

			Places->Forget();
			TestTrue(TEXT("A new day"), Save->Apply(*Read));
			TestTrue(TEXT("The bed's place"), Places->Find(EFarmStationKind::Bed) == FIntPoint(1, 0));
			TestTrue(TEXT("The bank never had one"), Places->Find(EFarmStationKind::Bank) == FIntPoint::NoneValue);

			Places->Set(EFarmStationKind::Bed, FIntPoint(2, 0));
			Save->Apply(*Read);
			TestTrue(TEXT("Stands where it stood"), Places->Find(EFarmStationKind::Bed) == FIntPoint(2, 0));
		});

		It("keeps goods in the inventory and drops one whose asset is gone", [this]()
		{
			AddExpectedMessage(TEXT("NoSuchItem"), EAutomationExpectedMessageFlags::Contains, -1);
			// The class default object resolves from its path, like an asset would.
			const auto Item = FItemKey::OfGoods(GetDefault<UItemType>());
			FFarmInventory Inventory;
			Inventory.Add(Item, 4);
			TArray<FSavedItemStack> Saved;
			FarmSave::SaveItems(Inventory, Saved);
			auto& Gone = Saved.AddDefaulted_GetRef();
			Gone.Kind = EItemKind::Goods;
			Gone.Item = FSoftObjectPath(TEXT("/Game/NoSuchItem.NoSuchItem"));
			Gone.Count = 1;

			FFarmInventory Loaded;
			TestEq(*this, TEXT("Dropped"), FarmSave::LoadItems(Saved, Loaded), 1);
			TestEq(*this, TEXT("Kept"), Loaded.Count(Item), 4);
		});
	});

	Describe("The henhouse", [this]()
	{
		It("is built, filled and fed for money", [this]()
		{
			FFarmerTestWorld Test;
			const auto Context = MakeContext(Test);
			const auto& Yard = Context.Animals->GetYard();
			const int32 Start = Test.Farmer->GetMoney();

			TestFalse(TEXT("Too poor"), Use(Context, EStationVerb::BuildHenhouse));
			TestFalse(TEXT("Nothing built"), Yard.bBuilt);
			TestEq(*this, TEXT("Nothing paid"), Test.Farmer->GetMoney(), Start);

			Test.Farmer->AddMoney(2000 - Start);
			TestFalse(TEXT("No hens before the house"), Use(Context, EStationVerb::BuyHen));
			TestTrue(TEXT("Built"), Use(Context, EStationVerb::BuildHenhouse));
			TestEq(*this, TEXT("400g"), Test.Farmer->GetMoney(), 1600);
			TestFalse(TEXT("Once"), Use(Context, EStationVerb::BuildHenhouse));

			TestTrue(TEXT("Feed"), Use(Context, EStationVerb::BuyFeed));
			TestEq(*this, TEXT("Ten"), Yard.Feed, 10);
			TestEq(*this, TEXT("30g"), Test.Farmer->GetMoney(), 1570);

			for (int32 Hen = 0; Hen < Yard.GetPlaces(); ++Hen) TestTrue(TEXT("Hen"), Use(Context, EStationVerb::BuyHen));
			TestFalse(TEXT("Full"), Use(Context, EStationVerb::BuyHen));
			TestEq(*this, TEXT("Four hens"), Test.Farmer->GetMoney(), 970);
		});

		It("never spends money on a tap once it stands", [this]()
		{
			FFarmerTestWorld Test;
			const auto Context = MakeContext(Test);
			Context.Animals->Change([](FAnimalYard& InOutYard) { return InOutYard.Build(); });
			const auto Options = FarmStations::GetOptions(EFarmStationKind::Henhouse, {}, Context);
			if (!TestFalse(TEXT("Has choices"), Options.IsEmpty())) return;
			TestTrue(TEXT("Eggs first"), Options[0].Verb == EStationVerb::TakeEggs);
			TestFalse(TEXT("None yet"), Options[0].bEnabled);
		});

		It("gives eggs that can be shipped or hatched", [this]()
		{
			const auto* Egg = FarmItems::GetEgg();
			if (!TestNotNull(TEXT("The egg's asset"), Egg)) return;

			FFarmerTestWorld Test;
			const auto Context = MakeContext(Test);
			Test.Farmer->AddMoney(1000);
			Use(Context, EStationVerb::BuildHenhouse);
			Use(Context, EStationVerb::BuyIncubator);
			Context.Animals->Change([](FAnimalYard& InOutYard) { InOutYard.Eggs = 3; return true; });

			TestTrue(TEXT("Collected"), Use(Context, EStationVerb::TakeEggs));
			TestEq(*this, TEXT("Carried"), Test.Farmer->GetInventory().Count(FItemKey::OfGoods(Egg)), 3);
			TestEq(*this, TEXT("Empty nest"), Context.Animals->GetYard().Eggs, 0);

			TestTrue(TEXT("Into the incubator"), Use(Context, EStationVerb::PlaceEgg));
			TestFalse(TEXT("It holds one"), Use(Context, EStationVerb::PlaceEgg));
			TestEq(*this, TEXT("Two left"), Test.Farmer->GetInventory().Count(FItemKey::OfGoods(Egg)), 2);

			const auto Ship = FarmStations::GetOptions(EFarmStationKind::ShippingBin, {}, Context);
			TestTrue(TEXT("Ship all"), FarmStations::Do(Ship[0], Context));
			TestEq(*this, TEXT("12g each"), Context.Shipping->GetBinValue(), 24);
		});
	});

	Describe("The market", [this]()
	{
		It("pays less for a flood of eggs, and still knows it after a load", [this]()
		{
			const auto* Egg = FarmItems::GetEgg();
			if (!TestNotNull(TEXT("The egg's asset"), Egg)) return;

			FFarmerTestWorld Test;
			Test.World->GetSubsystem<UTileWorldSubsystem>()->SetGrid(MakeGrid({ TEXT("GG") }));
			auto* Shipping = Test.World->GetSubsystem<UShippingSubsystem>();
			const auto Item = FItemKey::OfGoods(Egg);
			TestEq(*this, TEXT("Two at full price"), Shipping->GetShipValue(Item, 2), 2 * Egg->SellPrice);
			TestTrue(TEXT("Forty for less"), Shipping->GetShipValue(Item, 40) < 40 * Egg->SellPrice);

			Shipping->Ship(Item, 40);
			Shipping->SellAll();
			const int32 After = Shipping->GetShipValue(Item, 1);
			TestTrue(TEXT("The next one too"), After < Egg->SellPrice);

			auto* Save = Test.World->GetSubsystem<UFarmSaveSubsystem>();
			auto* Saved = NewObject<UFarmSaveGame>();
			Save->Capture(*Saved);
			Shipping->Restore(FFarmInventory(), FFarmInventory());
			FString Error;
			if (!TestTrue(TEXT("Loaded"), Save->Apply(*Saved, &Error))) AddError(Error);
			TestEq(*this, TEXT("Same price after a load"), Shipping->GetShipValue(Item, 1), After);
		});
	});

	Describe("The ground", [this]()
	{
		It("is closed to hens by a fence", [this]()
		{
			FFarmerTestWorld Test;
			auto* Tiles = Test.World->GetSubsystem<UTileWorldSubsystem>();
			Tiles->SetGrid(MakeGrid({ TEXT("GGG") }));
			auto IsFree = [Tiles](const FIntPoint& InTile) { return AnimalWalk::IsFree(Tiles->GetGrid().GetTile(InTile)); };
			const auto* Fence = Cast<UPlaceableType>(UCraftBook::Get().FindItem(TEXT("Fence")));
			if (!TestNotNull(TEXT("A fence"), Fence)) return;

			FTileChangeContext Context;
			Context.Source = ETileMutationSource::Gameplay;
			TestTrue(TEXT("Open before"), IsFree(FIntPoint(2, 0)));
			TestTrue(TEXT("Placed"), Test.World->GetSubsystem<UPlaceableSubsystem>()->Place(FIntPoint(2, 0), *Fence, Context));
			TestTrue(TEXT("Only away from it"), AnimalWalk::Wander(Tiles->GetGrid(), FIntPoint(1, 0), FIntPoint(1, 0), 0.f, IsFree) == FIntPoint(0, 0));
		});

		It("has room for a lot only where it is flat and whole", [this]()
		{
			const auto Grid = MakeGrid({ TEXT("GWGGG"), TEXT("GGGGG"), TEXT("GGGGG") });
			auto IsGood = [&Grid](const FIntPoint& InTile) { return AnimalWalk::IsFree(Grid.GetTile(InTile)); };
			const FIntPoint Size(3, 2);
			TestFalse(TEXT("Water in it"), StationLot::Fits(Grid, FIntPoint(0, 0), Size, IsGood));
			TestTrue(TEXT("Fits"), StationLot::Fits(Grid, FIntPoint(2, 0), Size, IsGood));
			TestFalse(TEXT("Over the edge"), StationLot::Fits(Grid, FIntPoint(3, 1), Size, IsGood));
			TestTrue(TEXT("The nearest"), StationLot::Find(Grid, FIntPoint(1, 0), Size, 3, IsGood) == FIntPoint(2, 0));
			TestFalse(TEXT("Too deep"), StationLot::Fits(Grid, FIntPoint(2, 0), FIntPoint(3, 4), IsGood));
			TestTrue(TEXT("None"), StationLot::Find(MakeGrid({ TEXT("GGG") }), FIntPoint(0, 0), Size, 3, [](const FIntPoint&) { return true; }) == FIntPoint::NoneValue);
		});

		It("is as near to a big station as its nearest side", [this]()
		{
			const FIntPoint Corner(10, 10);
			const FIntPoint Size(5, 4);
			TestTrue(TEXT("Front"), Corner + StationLot::GetFrontOffset(Size) == FIntPoint(12, 13));
			TestEq(*this, TEXT("On it"), StationLot::GetDistance(Corner, Size, FIntPoint(14, 13)), 0);
			TestEq(*this, TEXT("Beside its back"), StationLot::GetDistance(Corner, Size, FIntPoint(15, 10)), 1);
			TestEq(*this, TEXT("Behind its corner"), StationLot::GetDistance(Corner, Size, FIntPoint(8, 9)), 2);
			TestEq(*this, TEXT("In front"), StationLot::GetDistance(Corner, Size, FIntPoint(12, 16)), 3);
		});

		It("finds open ground on the same level for who stands in the way", [this]()
		{
			FFarmerTestWorld Test;
			auto* Tiles = Test.World->GetSubsystem<UTileWorldSubsystem>();
			Tiles->SetGrid(MakeGrid({ TEXT("WGGG") }));
			FTileChangeContext Context;
			Context.Source = ETileMutationSource::Gameplay;
			for (const int32 X : { 1, 2 }) Tiles->MutateTile(FIntPoint(X, 0), FTileMutation().SetFlag(ETileFlags::Occupied, true), Context);
			TestTrue(TEXT("Past the station and off the water"), StationLot::FindStandingTile(Tiles->GetGrid(), FIntPoint(1, 0)) == FIntPoint(3, 0));
		});

		It("keeps hens off water, farmland and far ground", [this]()
		{
			const auto Grid = MakeGrid({ TEXT("GGWF") });
			auto IsFree = [&Grid](const FIntPoint& InTile) { return AnimalWalk::IsFree(Grid.GetTile(InTile)); };
			for (const float Roll : { 0.f, 0.5f, 1.f })
			{
				TestTrue(TEXT("Only back"), AnimalWalk::Wander(Grid, FIntPoint(1, 0), FIntPoint(0, 0), Roll, IsFree) == FIntPoint(0, 0));
			}
			const FIntPoint Far(-AnimalWalk::YardRadius - 1, 0);
			TestTrue(TEXT("Stays when all is too far"), AnimalWalk::Wander(Grid, FIntPoint(0, 0), Far, 0.f, IsFree) == FIntPoint(0, 0));
		});
	});
}

#endif
