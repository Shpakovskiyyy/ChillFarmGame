// Specs for the field in the game (D52): how soil, neighbours, water, storms, compost and time change a crop,
// the harvest's quality on its way to the market, and all of it coming back from a save.
// The rules under it have specs of their own.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "CraftBook.h"
#include "CropBook.h"
#include "CropSubsystem.h"
#include "CropType.h"
#include "DayCycleSubsystem.h"
#include "FarmActions.h"
#include "FarmerTestWorld.h"
#include "FarmSaveGame.h"
#include "FarmSaveSubsystem.h"
#include "FieldNews.h"
#include "Heatwave.h"
#include "ItemRules.h"
#include "PlaceableSubsystem.h"
#include "PlacedThings.h"
#include "ShippingSubsystem.h"
#include "SoilFertility.h"
#include "TileFarming.h"
#include "TileWorldSubsystem.h"

#include "Kismet/GameplayStatics.h"

using namespace TileTestUtils;

namespace FieldSpecPrivate
{
	const FIntPoint Field(1, 1);

	FItemKey FieldGoods(FName InId) { return FItemKey::OfGoods(UCraftBook::Get().FindItem(InId)); }
	const UCropType& BookCrop(FName InId) { return *UCropBook::Get().FindCrop(InId); }

	UCropType* MakeFieldCrop(int32 InNights, int32 InYield = 1)
	{
		auto* Type = NewObject<UCropType>();
		Type->Stages.Reset();
		Type->Stages.AddDefaulted_GetRef().Days = InNights;
		Type->Stages.AddDefaulted();
		Type->HarvestYield = InYield;
		return Type;
	}

	// Subsystems made by hand and bound to each other, on nine fields.
	struct FFieldFarm
	{
		UTileWorldSubsystem* Tiles = NewObject<UTileWorldSubsystem>();
		UCropSubsystem* Crops = NewObject<UCropSubsystem>();
		UPlaceableSubsystem* Things = NewObject<UPlaceableSubsystem>();
		UDayCycleSubsystem* Days = NewObject<UDayCycleSubsystem>();
		UFarmSaveSubsystem* Save = NewObject<UFarmSaveSubsystem>();

		FFieldFarm()
		{
			Tiles->SetGrid(MakeGrid({ TEXT("FFFG"), TEXT("FFFG"), TEXT("FFFG") }));
			Crops->BindToTileWorld(*Tiles);
			Things->Bind(*Tiles, Crops, nullptr);
			Days->Bind(*Tiles, *Crops, nullptr, Things, nullptr);
			Save->Bind(*Tiles, *Crops, Days, nullptr, nullptr, Things, nullptr);
		}

		const FTileData& Tile() const { return Tiles->GetGrid().GetTile(Field); }
		const FCropState& State() const { return Crops->FindCrop(Field)->State; }

		void Set(const FTileMutation& InMutation) const { Tiles->MutateTile(Field, InMutation, FTileChangeContext()); }

		void Nights(int32 InCount, bool bInWatered) const
		{
			for (int32 Night = 0; Night < InCount; ++Night)
			{
				Set(FTileMutation().SetWater(bInWatered ? 60 : 0));
				Days->StartNextDay();
			}
		}
	};
}


BEGIN_DEFINE_SPEC(FFieldSpec, "ChillFarmGame.Farming.Field", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FFieldSpec)

void FFieldSpec::Define()
{
	using namespace FieldSpecPrivate;

	Describe("The crop book", [this]()
	{
		It("has two crops for every season, one for winter, and different names", [this]()
		{
			const auto& Book = UCropBook::Get();
			TSet<FName> Ids;
			for (const UCropType* Crop : Book.Crops)
			{
				Ids.Add(Crop->GetCropId());
				TestEq(*this, Crop->GetName() + TEXT(": stages"), Crop->NumStages(), 4);
				TestTrue(Crop->GetName() + TEXT(": found again by path"), FSoftObjectPath(Crop).TryLoad() == Crop);
			}
			TestEq(*this, TEXT("Names"), Ids.Num(), Book.Crops.Num());
			for (const auto Season : { EFarmSeason::Spring, EFarmSeason::Summer, EFarmSeason::Autumn, EFarmSeason::Winter })
			{
				int32 Count = 0;
				for (const UCropType* Crop : Book.Crops) if (Crop->GrowsIn(Season)) ++Count;
				TestTrue(TEXT("Enough to rotate"), Count >= 2);
			}
			for (const auto& Pair : Book.Companions) TestTrue(TEXT("A pair of crops there are"), Book.FindCrop(Pair.A) && Book.FindCrop(Pair.B));
			TestTrue(TEXT("The first grows in spring"), Book.Crops[0]->GrowsIn(EFarmSeason::Spring));
		});

		It("names a model for every stage, and a giant one for the crops that can be", [this]()
		{
			for (const UCropType* Crop : UCropBook::Get().Crops)
			{
				const auto Name = Crop->GetName();
				const TArray<FString> Models = { TEXT("SM_Seeds"), TEXT("SM_") + Name + TEXT("_Sprout"), TEXT("SM_") + Name + TEXT("_Young"), TEXT("SM_") + Name };
				for (int32 Stage = 0; Stage < Models.Num(); ++Stage) TestEq(*this, Name, Crop->Stages[Stage].Model.GetAssetName(), Models[Stage]);
				TestEq(*this, Name + TEXT(": giant"), Crop->GiantModel.GetAssetName(), Crop->bCanBeGiant ? TEXT("SM_Giant") + Name : FString());
			}
		});

		It("keeps the seed still in the wind", [this]()
		{
			for (const UCropType* Crop : UCropBook::Get().Crops)
			{
				TestEqual(Crop->GetName() + TEXT(": seed"), Crop->GetWindResponse(0), 0.f);
				TestEqual(Crop->GetName() + TEXT(": ripe"), Crop->GetWindResponse(Crop->GetLastStage()), Crop->WindResponse);
				TestTrue(Crop->GetName() + TEXT(": moves"), Crop->WindResponse > 0.f && Crop->WindResponse <= 1.f);
			}
		});

		It("loads a model instead of its stand-in only when the model is there", [this]()
		{
			const TSoftObjectPtr<UStaticMesh> There(FSoftObjectPath(TEXT("/Engine/BasicShapes/Cube.Cube")));
			const TSoftObjectPtr<UStaticMesh> Missing(FSoftObjectPath(TEXT("/Game/ChillFarmGame/Crops/SM_NoSuchCrop.SM_NoSuchCrop")));
			const TSoftObjectPtr<UStaticMesh> StandIn(FSoftObjectPath(TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));
			auto* Crop = NewObject<UCropType>();
			Crop->Stages.SetNum(1);
			Crop->Stages[0].Mesh = StandIn;
			auto GetPaths = [Crop]()
			{
				TArray<FSoftObjectPath> Paths;
				Crop->GetAssetPaths(Paths);
				return Paths;
			};

			Crop->Stages[0].Model = Missing;
			Crop->GiantModel = Missing;
			TestTrue(TEXT("The stand-in"), GetPaths() == TArray<FSoftObjectPath>{ StandIn.ToSoftObjectPath() });
			Crop->Stages[0].Model = There;
			TestTrue(TEXT("The model"), GetPaths() == TArray<FSoftObjectPath>{ There.ToSoftObjectPath() });
		});
	});

	Describe("Growth", [this]()
	{
		It("ripens a tended crop in its normal nights, and takes from the soil", [this]()
		{
			const FFieldFarm Farm;
			Farm.Crops->Plant(Field, *MakeFieldCrop(4));
			Farm.Nights(3, true);
			TestFalse(TEXT("Not early"), Farm.Crops->CanHarvest(Field));
			Farm.Nights(1, true);
			TestTrue(TEXT("Ripe"), Farm.Crops->CanHarvest(Field));
			TestEq(*this, TEXT("One less a night"), static_cast<int32>(Farm.Tile().Fertility), 46);
			Farm.Nights(3, true);
			TestEq(*this, TEXT("A ripe crop takes nothing"), static_cast<int32>(Farm.Tile().Fertility), 46);
		});

		It("lets a restoring crop feed the soil, up to its cap", [this]()
		{
			const FFieldFarm Farm;
			auto* Type = MakeFieldCrop(9);
			Type->Demand = ECropDemand::Restoring;
			Farm.Set(FTileMutation().SetFertility(77));
			Farm.Crops->Plant(Field, *Type);
			Farm.Nights(4, true);
			TestEq(*this, TEXT("Cap"), static_cast<int32>(Farm.Tile().Fertility), SoilFertility::RestoredFertility);
		});

		It("is faster on good soil and beside companions, slower in shade and planted again", [this]()
		{
			const FFieldFarm Farm;
			const auto Speed = [&Farm]() { return Farm.Crops->GetGrowthSpeed(Field); };
			Farm.Crops->Plant(Field, BookCrop(TEXT("Bean")));
			const auto Normal = Speed();
			TestEqual(TEXT("About a night a night"), Normal, 1.05f, 0.001f);

			Farm.Set(FTileMutation().SetFertility(100));
			TestTrue(TEXT("Good soil"), Speed() > Normal);
			Farm.Set(FTileMutation().SetFertility(50));

			// Corn helps beans, and shades them once it is up.
			FCropState Up;
			Up.Stage = 1;
			Farm.Crops->Plant(FIntPoint(0, 0), BookCrop(TEXT("Corn")));
			TestEqual(TEXT("Companion"), Speed(), Normal * 1.1f, 0.001f);
			Farm.Crops->RestoreCrop(FIntPoint(2, 0), BookCrop(TEXT("Corn")), Up);
			TestEqual(TEXT("Shade"), Speed(), Normal * 1.1f * 0.8f, 0.001f);

			const FFieldFarm Again;
			auto* Type = MakeFieldCrop(1);
			for (int32 Round = 0; Round < 2; ++Round)
			{
				Again.Crops->Plant(Field, *Type);
				Again.Set(FTileMutation().SetFertility(50));
				if (Round == 0) TestEqual(TEXT("First time"), Again.Crops->GetGrowthSpeed(Field), Normal, 0.001f);
				else TestEqual(TEXT("The same again"), Again.Crops->GetGrowthSpeed(Field), Normal * 0.95f, 0.001f);
				Again.Nights(2, true);
				Again.Crops->Harvest(Field);
			}
		});

		It("never kills a neglected crop, and care brings it back", [this]()
		{
			const FFieldFarm Farm;
			Farm.Crops->Plant(Field, *MakeFieldCrop(9));
			Farm.Nights(30, false);
			if (!TestTrue(TEXT("Alive"), Farm.Crops->HasCrop(Field))) return;
			TestEq(*this, TEXT("Weak"), static_cast<int32>(Farm.State().Health), CropGrowth::MinHealth);
			TestEq(*this, TEXT("No growth"), static_cast<int32>(Farm.State().DaysInStage), 0);
			Farm.Nights(4, true);
			TestTrue(TEXT("Better"), Farm.State().Health > CropGrowth::MinHealth);
		});

		It("lets a storm hurt but not kill, and fences keep it off", [this]()
		{
			const FFieldFarm Farm;
			Farm.Crops->Plant(Field, *MakeFieldCrop(9));
			const FIntPoint Fence[] = { FIntPoint(3, 1) };
			int32 Sheltered = 0;
			for (int32 Day = 1; Day <= 40; ++Day) Sheltered += Farm.Crops->HitByStorm(7, Day, Fence);
			TestEq(*this, TEXT("Sheltered"), Sheltered, 0);

			int32 Hits = 0;
			for (int32 Day = 1; Day <= 40; ++Day) Hits += Farm.Crops->HitByStorm(7, Day, {});
			TestTrue(TEXT("Hit"), Hits > 3);
			TestEq(*this, TEXT("Still there"), static_cast<int32>(Farm.State().Health), CropGrowth::MinHealth);
		});
	});

	Describe("The harvest", [this]()
	{
		It("gets worse with waiting, and the crop falls in the end", [this]()
		{
			const FFieldFarm Farm;
			Farm.Crops->Plant(Field, *MakeFieldCrop(1, 4));
			Farm.Nights(1, true);
			const auto Harvest = [&Farm]() { return Farm.Crops->GetHarvest(Field); };
			TestTrue(TEXT("Good"), Harvest().Count == 4 && Harvest().Quality == EHarvestQuality::Good);
			Farm.Nights(6, false);
			TestTrue(TEXT("Still good after a week, dry or not"), Harvest().Count == 4 && Harvest().Quality == EHarvestQuality::Good);
			Farm.Nights(1, false);
			TestTrue(TEXT("Overripe: half of it"), Harvest().Count == 2 && Harvest().Quality == EHarvestQuality::Normal);
			TestEq(*this, TEXT("Counted"), Farm.Crops->CountRipe(ECropRipeness::Overripe), 1);
			Farm.Nights(7, false);
			TestTrue(TEXT("Rotten"), Harvest().Count == 1 && Harvest().bRotten);
			Farm.Nights(7, false);
			TestFalse(TEXT("Fallen"), Farm.Crops->HasCrop(Field));
		});

		It("clears a rotten crop into the pockets, and the field can be planted again", [this]()
		{
			FFarmerTestWorld Test;
			auto* Crops = Test.World->GetSubsystem<UCropSubsystem>();
			Test.World->GetSubsystem<UTileWorldSubsystem>()->SetGrid(MakeGrid({ TEXT("F") }));
			FCropState Rotten;
			Rotten.Stage = 1;
			Rotten.NightsRipe = 14;
			auto* Type = MakeFieldCrop(1, 5);
			const FIntPoint Tile(0, 0);
			Crops->RestoreCrop(Tile, *Type, Rotten);

			const auto Result = Test.Farmer->DoFarmAction(TileFarming::EFarmAction::Harvest, Tile, FFarmToolSlot::MakeTool(EFarmTool::Hand));
			TestTrue(TEXT("Done"), Result.bDone && !Result.Crop && Result.Item);
			TestEq(*this, TEXT("Rotten crop"), Test.Farmer->GetInventory().Count(FieldGoods(UCraftBook::RottenCropId)), 1);
			TestEq(*this, TEXT("No produce"), Test.Farmer->GetInventory().Count(EItemKind::Produce, Type), 0);
			TestTrue(TEXT("Planted again"), Crops->Plant(Tile, *Type));
		});

		It("uses the worst first and keeps qualities apart", [this]()
		{
			const auto* Type = MakeFieldCrop(1);
			FFarmInventory Items;
			for (const auto Quality : { EHarvestQuality::Good, EHarvestQuality::Poor, EHarvestQuality::Normal }) Items.Add(FItemKey::OfCrop(EItemKind::Produce, Type, Quality), 2);
			TestEq(*this, TEXT("All"), Items.Count(EItemKind::Produce, Type), 6);
			TestFalse(TEXT("Too many"), Items.Remove(EItemKind::Produce, Type, 7));
			TestTrue(TEXT("Three"), Items.Remove(EItemKind::Produce, Type, 3));
			TestEq(*this, TEXT("Poor"), Items.Count(FItemKey::OfCrop(EItemKind::Produce, Type, EHarvestQuality::Poor)), 0);
			TestEq(*this, TEXT("Normal"), Items.Count(FItemKey::OfCrop(EItemKind::Produce, Type)), 1);
			TestEq(*this, TEXT("Good"), Items.Count(FItemKey::OfCrop(EItemKind::Produce, Type, EHarvestQuality::Good)), 2);
		});

		It("sells by quality, and mixing qualities never beats all good", [this]()
		{
			auto* Type = MakeFieldCrop(1);
			Type->SellPrice = 100;
			const auto Value = [Type](int32 InGood, int32 InNormal, int32 InPoor)
			{
				auto* Shipping = NewObject<UShippingSubsystem>();
				Shipping->Ship(FItemKey::OfCrop(EItemKind::Produce, Type, EHarvestQuality::Poor), InPoor);
				Shipping->Ship(FItemKey::OfCrop(EItemKind::Produce, Type), InNormal);
				Shipping->Ship(FItemKey::OfCrop(EItemKind::Produce, Type, EHarvestQuality::Good), InGood);
				return Shipping->GetBinValue();
			};
			TestEq(*this, TEXT("Good"), Value(1, 0, 0), 125);
			TestEq(*this, TEXT("Poor"), Value(0, 0, 1), 75);
			TestTrue(TEXT("Sixty mixed"), Value(20, 20, 20) < Value(60, 0, 0) && Value(20, 20, 20) > Value(0, 0, 60));

			auto* Shipping = NewObject<UShippingSubsystem>();
			FFarmInventory Items;
			Items.Add(FItemKey::OfCrop(EItemKind::Produce, Type, EHarvestQuality::Good), 30);
			Items.Add(FItemKey::OfCrop(EItemKind::Produce, Type), 30);
			const int32 Shown = Shipping->GetShipValue(Items);
			for (const auto& Stack : Items.GetStacks()) Shipping->Ship(Stack.GetKey(), Stack.Count);
			TestEq(*this, TEXT("Paid as shown"), Shipping->SellAll().Total, Shown);
			TestEq(*this, TEXT("The market saw one crop"), Shipping->GetRecentlySold().Count(FItemKey::OfCrop(EItemKind::Produce, Type)), 60);
		});
	});

	Describe("Compost and seeds", [this]()
	{
		It("spreads compost from the wheel only, on the soil and the crop", [this]()
		{
			using TileFarming::EFarmAction;
			FFarmerTestWorld Test;
			auto* Tiles = Test.World->GetSubsystem<UTileWorldSubsystem>();
			auto* Crops = Test.World->GetSubsystem<UCropSubsystem>();
			Tiles->SetGrid(MakeGrid({ TEXT("F") }));
			const FIntPoint Tile(0, 0);
			const auto Hand = FFarmToolSlot::MakeTool(EFarmTool::Hand);
			Crops->Plant(Tile, *MakeFieldCrop(5));
			const auto Before = Crops->GetGrowthSpeed(Tile);

			TestFalse(TEXT("None carried"), Test.Farmer->DoFarmAction(EFarmAction::Fertilize, Tile, Hand).bDone);
			Test.Farmer->AddItem(FieldGoods(UCraftBook::CompostId), 1);
			TestTrue(TEXT("Done"), Test.Farmer->DoFarmAction(EFarmAction::Fertilize, Tile, Hand).bDone);
			TestEq(*this, TEXT("Used up"), Test.Farmer->GetInventory().Count(FieldGoods(UCraftBook::CompostId)), 0);
			TestEq(*this, TEXT("Better soil"), static_cast<int32>(Tiles->GetGrid().GetTile(Tile).Fertility), 60);
			TestTrue(TEXT("Faster"), Crops->GetGrowthSpeed(Tile) > Before);

			TileFarming::FFarmActionInput Input;
			Input.bHasCompost = true;
			FTileData Full;
			Full.Type = ETileType::Farmland;
			Full.Water = 100;
			TestTrue(TEXT("On the wheel"), TileFarming::GetAllowedActions(Full, Input).Contains(EFarmAction::Fertilize));
			TestTrue(TEXT("Not by a tap"), TileFarming::ChooseAction(Full, Input) != EFarmAction::Fertilize);
		});

		It("digs up a growing crop from the wheel only, and the field can be planted again", [this]()
		{
			using TileFarming::EFarmAction;
			FFarmerTestWorld Test;
			auto* Tiles = Test.World->GetSubsystem<UTileWorldSubsystem>();
			auto* Crops = Test.World->GetSubsystem<UCropSubsystem>();
			Tiles->SetGrid(MakeGrid({ TEXT("F") }));
			const FIntPoint Tile(0, 0);
			const auto Hoe = FFarmToolSlot::MakeTool(EFarmTool::Hoe);
			auto* Type = MakeFieldCrop(5);

			TestFalse(TEXT("Nothing to dig up"), Test.Farmer->DoFarmAction(EFarmAction::DigUp, Tile, Hoe).bDone);
			Crops->Plant(Tile, *Type);
			const float Before = Test.Farmer->GetEnergy();
			TestTrue(TEXT("Done"), Test.Farmer->DoFarmAction(EFarmAction::DigUp, Tile, Hoe).bDone);
			TestFalse(TEXT("Gone"), Crops->HasCrop(Tile));
			TestEqual(TEXT("Costs as much as tilling"), Test.Farmer->GetEnergy(), Before - Test.Farmer->GetEnergyCost(EFarmAction::Till));
			TestEq(*this, TEXT("The seed is lost"), Test.Farmer->GetInventory().Count(EItemKind::Seed, Type), 0);
			TestEq(*this, TEXT("Still a field"), Tiles->GetGrid().GetTile(Tile).Type, ETileType::Farmland);
			TestTrue(TEXT("Planted again"), Crops->Plant(Tile, *Type));

			FTileData Full;
			Full.Type = ETileType::Farmland;
			Full.Water = 100;
			TileFarming::FFarmActionInput Input;
			Input.bHasCrop = true;
			TestTrue(TEXT("On the wheel"), TileFarming::GetAllowedActions(Full, Input).Contains(EFarmAction::DigUp));
			TestEq(*this, TEXT("Not by a tap"), TileFarming::ChooseAction(Full, Input), EFarmAction::None);
			TestEq(*this, TEXT("Not by the hoe"), FarmTools::ActionFor(EFarmTool::Hoe, Full, Input), EFarmAction::None);
			Input.bCropRipe = true;
			TestFalse(TEXT("A ripe one is harvested"), TileFarming::GetAllowedActions(Full, Input).Contains(EFarmAction::DigUp));
		});

		It("turns crops into compost, and gives everything back when picked up", [this]()
		{
			const FFieldFarm Farm;
			const FIntPoint Tile(3, 0);
			auto* Farmer = NewObject<UFarmerComponent>();
			const auto* Bin = Cast<UPlaceableType>(UCraftBook::Get().FindItem(TEXT("CompostBin")));
			if (!TestTrue(TEXT("Placed"), Bin && Farm.Things->Place(Tile, *Bin, FTileChangeContext()))) return;

			const auto Do = [&](EThingVerb InVerb)
			{
				const auto Options = PlacedThings::GetOptions(*Farm.Things->FindThing(Tile), *Farmer);
				const auto* Option = Options.FindByPredicate([InVerb](const FThingOption& InOption) { return InOption.Verb == InVerb; });
				FText Message;
				return Option && PlacedThings::Do(*Option, Tile, *Farm.Things, *Farmer, Message);
			};
			Farmer->AddItem(FieldGoods(UCraftBook::RottenCropId), 4);
			Farmer->AddItem(EItemKind::Produce, MakeFieldCrop(1), 5);
			TestTrue(TEXT("Rotten ones in"), Do(EThingVerb::AddRotten));
			TestTrue(TEXT("Three fresh ones in"), Do(EThingVerb::AddFresh));
			TestEq(*this, TEXT("Seven"), Farm.Things->FindThing(Tile)->Waiting, 7);
			for (int32 Night = 0; Night < 2; ++Night) Farm.Things->PassNight(1, EWeatherType::Clear);
			TestTrue(TEXT("Compost"), Do(EThingVerb::TakeCompost));
			TestEq(*this, TEXT("One"), Farmer->GetInventory().Count(FieldGoods(UCraftBook::CompostId)), 1);
			TestTrue(TEXT("Picked up"), Do(EThingVerb::PickUp));
			TestEq(*this, TEXT("The rest comes back"), Farmer->GetInventory().Count(FieldGoods(UCraftBook::RottenCropId)), 4);
		});

		It("makes more seeds from better crops", [this]()
		{
			const FFieldFarm Farm;
			const FIntPoint Tile(3, 0);
			auto* Farmer = NewObject<UFarmerComponent>();
			const auto* Maker = Cast<UPlaceableType>(UCraftBook::Get().FindItem(TEXT("SeedMaker")));
			if (!TestTrue(TEXT("Placed"), Maker && Farm.Things->Place(Tile, *Maker, FTileChangeContext()))) return;

			const auto* Type = MakeFieldCrop(1);
			int32 Before = 0;
			for (const auto Quality : { EHarvestQuality::Poor, EHarvestQuality::Normal, EHarvestQuality::Good })
			{
				Farmer->AddItem(FItemKey::OfCrop(EItemKind::Produce, Type, Quality), 1);
				const auto Options = PlacedThings::GetOptions(*Farm.Things->FindThing(Tile), *Farmer);
				const auto* Tap = PlacedThings::FindTapOption(Options);
				FText Message;
				TestTrue(TEXT("Made"), Tap && PlacedThings::Do(*Tap, Tile, *Farm.Things, *Farmer, Message));
				const int32 Seeds = Farmer->GetInventory().Count(EItemKind::Seed, Type);
				TestEq(*this, TEXT("Seeds"), Seeds - Before, 1 + static_cast<int32>(Quality));
				Before = Seeds;
			}
			TestEq(*this, TEXT("Crops used"), Farmer->GetInventory().Count(EItemKind::Produce, Type), 0);
		});
	});

	Describe("The morning", [this]()
	{
		It("says only what matters", [this]()
		{
			TestTrue(TEXT("Nothing"), FFieldNews().GetLines().IsEmpty());
			FFieldNews News;
			News.StormHits = 2;
			News.Pests = 4;
			News.Overripe = 1;
			News.Rotten = 3;
			News.HotDays = Heatwave::HeatwaveDayCount;
			TestEq(*this, TEXT("Lines"), News.GetLines().Num(), 5);
		});
	});

	Describe("A save", [this]()
	{
		It("brings back every new value", [this]()
		{
			const FFieldFarm Farm;
			const FIntPoint BinTile(3, 0);
			const auto& Kale = BookCrop(TEXT("Kale"));
			FCropState State;
			State.Stage = 1;
			State.DaysInStage = 1;
			State.Progress = 42;
			State.Health = 55;
			State.Stress = 3;
			State.Fertilizer = 2;
			State.bPests = true;
			TestTrue(TEXT("A growing crop"), Farm.Crops->RestoreCrop(Field, Kale, State));
			FCropState Ripe;
			Ripe.Stage = static_cast<uint8>(Kale.GetLastStage());
			Ripe.NightsRipe = 9;
			Farm.Crops->RestoreCrop(FIntPoint(0, 0), Kale, Ripe);
			Farm.Crops->RestoreRotation(FIntPoint(2, 2), { TEXT("Pea"), 2 });
			Farm.Things->Place(BinTile, *Cast<UPlaceableType>(UCraftBook::Get().FindItem(TEXT("CompostBin"))), FTileChangeContext());
			Farm.Things->Change(BinTile, [](FPlacedThing& InOutBin) { InOutBin.Amount = 2; InOutBin.Waiting = 7; InOutBin.NightsWorked = 1; });

			auto* Save = NewObject<UFarmSaveGame>();
			Farm.Save->Capture(*Save);
			TArray<uint8> Bytes;
			UGameplayStatics::SaveGameToMemory(Save, Bytes);
			const auto* Loaded = Cast<UFarmSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
			if (!TestNotNull(TEXT("Read back"), Loaded)) return;

			const FFieldFarm Fresh;
			FString Error;
			if (!TestTrue(TEXT("Applied"), Fresh.Save->Apply(*Loaded, &Error))) AddError(Error);
			if (!TestTrue(TEXT("Crops"), Fresh.Crops->HasCrop(Field) && Fresh.Crops->HasCrop(FIntPoint(0, 0)))) return;
			TestTrue(TEXT("Growing"), Fresh.State() == State);
			TestTrue(TEXT("The book's crop"), Fresh.Crops->FindCrop(Field)->Type == &Kale);
			TestTrue(TEXT("Waiting"), Fresh.Crops->FindCrop(FIntPoint(0, 0))->State == Ripe);
			const auto* Memory = Fresh.Crops->GetRotation().Find(FIntPoint(2, 2));
			TestTrue(TEXT("Rotation"), Memory && Memory->LastCrop == TEXT("Pea") && Memory->Repeats == 2);
			const auto* Bin = Fresh.Things->FindThing(BinTile);
			TestTrue(TEXT("Bin"), Bin && Bin->Amount == 2 && Bin->Waiting == 7 && Bin->NightsWorked == 1);
		});

		It("keeps the quality of what is carried, and reads older saves as healthy and normal", [this]()
		{
			const auto& Kale = BookCrop(TEXT("Kale"));
			auto* Farmer = NewObject<UFarmerComponent>();
			const auto Good = FItemKey::OfCrop(EItemKind::Produce, &Kale, EHarvestQuality::Good);
			Farmer->AddItem(Good, 3);
			Farmer->AddItem(EItemKind::Produce, &Kale, 2);
			FSavedFarmer Saved;
			Farmer->CaptureTo(Saved);
			auto* Loaded = NewObject<UFarmerComponent>();
			Loaded->RestoreFrom(Saved);
			TestEq(*this, TEXT("Good"), Loaded->GetInventory().Count(Good), 3);
			TestEq(*this, TEXT("Normal"), Loaded->GetInventory().Count(FItemKey::OfCrop(EItemKind::Produce, &Kale)), 2);

			// What a field an older save does not have reads as.
			TestTrue(TEXT("Item"), FSavedItemStack().Quality == EHarvestQuality::Normal);
			TestTrue(TEXT("Crop"), FSavedCrop().State.Health == 100 && FSavedCrop().State.Fertilizer == 0 && FSavedCrop().State.NightsRipe == 0);
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
