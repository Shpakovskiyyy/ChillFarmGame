// Cows and sheep (D59): the barn, the shared feed, milk, wool, the barn's choices and their save. The rules under them
// (MilkYield, WoolRegrowth) have specs of their own, and the churn, shelf and loom are in WorkshopSpec.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "FarmerTestWorld.h"
#include "TileTestUtils.h"

#include "AnimalSubsystem.h"
#include "AnimalWalk.h"
#include "BarnStation.h"
#include "CraftBook.h"
#include "FarmSaveGame.h"
#include "FarmSaveSubsystem.h"
#include "FarmStation.h"
#include "ItemType.h"
#include "TileWorldSubsystem.h"

using namespace TileTestUtils;

namespace HerdSpecPrivate
{
	// A barn with one animal of this kind, bought on day 1, and no henhouse.
	FAnimalYard MakeBarn(EHerdKind InKind, int32 InHappiness = 50, int32 InFeed = 0)
	{
		FAnimalYard Yard;
		Yard.BuildBarn();
		Yard.AddToHerd(InKind, 1);
		Yard.Herd[0].Happiness = InHappiness;
		Yard.AddFeed(InFeed);
		return Yard;
	}

	void RunNights(FAnimalYard& InOutYard, int32 InFirst, int32 InLast)
	{
		for (int32 Day = InFirst; Day <= InLast; ++Day) InOutYard.RunNight(Day);
	}

	bool UseBarn(const FStationContext& InContext, EStationVerb InVerb)
	{
		const auto Options = FarmStations::GetOptions(EFarmStationKind::Barn, {}, InContext);
		const auto* Option = Options.FindByPredicate([InVerb](const FStationOption& InOption) { return InOption.Verb == InVerb; });
		return Option && FarmStations::Do(*Option, InContext);
	}

	FItemKey HerdGoods(FName InId) { return FItemKey::OfGoods(UCraftBook::Get().FindItem(InId)); }
}

BEGIN_DEFINE_SPEC(FHerdSpec, "ChillFarmGame.Farming.Herd", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FHerdSpec)

void FHerdSpec::Define()
{
	using namespace HerdSpecPrivate;

	Describe("The barn", [this]()
	{
		It("needs no henhouse, and has six places", [this]()
		{
			FAnimalYard Yard;
			TestFalse(TEXT("No barn yet"), Yard.AddToHerd(EHerdKind::Cow, 1));
			TestTrue(TEXT("Build"), Yard.BuildBarn());
			TestFalse(TEXT("Build twice"), Yard.BuildBarn());
			TestFalse(TEXT("No room for hens"), Yard.AddHen(1));
			TestTrue(TEXT("Feed"), Yard.AddFeed(5));
			for (int32 Index = 0; Index < FAnimalYard::HerdPlaces; ++Index) TestTrue(TEXT("Fits"), Yard.AddToHerd(Index % 2 ? EHerdKind::Sheep : EHerdKind::Cow, 1));
			TestFalse(TEXT("Full"), Yard.AddToHerd(EHerdKind::Cow, 1));
			TestEq(*this, TEXT("Cows"), Yard.CountHerd(EHerdKind::Cow), 3);
		});

		It("shares ids, feed and petting with the hens", [this]()
		{
			auto Yard = MakeBarn(EHerdKind::Cow, 40, 1);
			Yard.Build();
			Yard.AddHen(1);
			TestEq(*this, TEXT("The next id"), Yard.Hens[0].Id, 2);
			TestEq(*this, TEXT("Eaters"), Yard.GetEaters(), 2);
			TestTrue(TEXT("Pet the cow"), Yard.Pet(1, 3));
			TestFalse(TEXT("Once a day"), Yard.Pet(1, 3));

			const auto Night = Yard.RunNight(3);
			TestEq(*this, TEXT("Hungry"), Night.Hungry, 1);
			TestEq(*this, TEXT("The unhappier cow ate"), Yard.FindInHerd(1)->Happiness, 48);
			TestEq(*this, TEXT("The hen did not"), Yard.FindHen(2)->Happiness, 35);
			TestTrue(TEXT("Found by id"), Yard.FindAnimal(1) && Yard.FindAnimal(2) && !Yard.FindAnimal(3));
		});
	});

	Describe("Milk", [this]()
	{
		It("comes every fed day, more when happy or brushed, and waits", [this]()
		{
			auto Plain = MakeBarn(EHerdKind::Cow, 10, 1);
			TestEq(*this, TEXT("One heart"), Plain.RunNight(1).Milk, 4);
			TestEq(*this, TEXT("None when hungry"), Plain.RunNight(2).Milk, 0);
			TestEq(*this, TEXT("The first still waits"), Plain.Milk, 4);

			auto Happy = MakeBarn(EHerdKind::Cow, 90, 1);
			Happy.Pet(1, 1);
			TestEq(*this, TEXT("Nine hearts and brushed"), Happy.RunNight(1).Milk, 8);
			TestEq(*this, TEXT("Taken"), Happy.TakeMilk(), 8);
			TestEq(*this, TEXT("Once"), Happy.TakeMilk(), 0);
		});
	});

	Describe("Wool", [this]()
	{
		It("grows in six fed days from the day it was bought or shorn", [this]()
		{
			auto Yard = MakeBarn(EHerdKind::Sheep, 50, 100);
			TestEq(*this, TEXT("None when bought"), Yard.GetWool(), 0);
			RunNights(Yard, 1, 5);
			TestEq(*this, TEXT("Morning of day 6"), Yard.GetWool(), 0);
			Yard.RunNight(6);
			TestEq(*this, TEXT("Morning of day 7"), Yard.GetWool(), 2);
			TestEq(*this, TEXT("Not more by waiting"), (RunNights(Yard, 7, 12), Yard.GetWool()), 2);
			TestEq(*this, TEXT("Shorn"), Yard.Shear(13), 2);
			RunNights(Yard, 13, 17);
			TestEq(*this, TEXT("Growing"), Yard.GetWool(), 0);
			Yard.RunNight(18);
			TestEq(*this, TEXT("Back"), Yard.GetWool(), 2);
		});

		It("is less after hunger, but never lost", [this]()
		{
			auto Hungry = MakeBarn(EHerdKind::Sheep);
			RunNights(Hungry, 1, 8);
			TestEq(*this, TEXT("Eight hungry nights"), Hungry.GetWool(), 0);
			Hungry.RunNight(9);
			TestEq(*this, TEXT("Nine"), Hungry.GetWool(), 1);

			auto Late = MakeBarn(EHerdKind::Sheep);
			RunNights(Late, 1, 5);
			Late.AddFeed(1);
			Late.RunNight(6);
			TestEq(*this, TEXT("One meal does not make up for five"), Late.GetWool(), 0);

			auto Ready = MakeBarn(EHerdKind::Sheep, 50, 6);
			RunNights(Ready, 1, 6);
			RunNights(Ready, 7, 20);
			TestEq(*this, TEXT("Kept through hungry nights"), Ready.GetWool(), 2);
		});
	});

	Describe("The barn's choices", [this]()
	{
		It("build, buy and collect", [this]()
		{
			FFarmerTestWorld Test;
			FStationContext Context;
			Context.Farmer = Test.Farmer;
			Context.Animals = Test.World->GetSubsystem<UAnimalSubsystem>();
			const auto& Yard = Context.Animals->GetYard();

			TestFalse(TEXT("Too poor"), UseBarn(Context, EStationVerb::BuildBarn));
			Test.Farmer->AddMoney(5000 - Test.Farmer->GetMoney());
			TestTrue(TEXT("Built"), UseBarn(Context, EStationVerb::BuildBarn));
			const auto Options = FarmStations::GetOptions(EFarmStationKind::Barn, {}, Context);
			TestTrue(TEXT("A tap is free"), Options[0].Verb == EStationVerb::TakeMilk && Options[0].Money == 0);
			TestTrue(TEXT("Animals and feed"), UseBarn(Context, EStationVerb::BuyCow) && UseBarn(Context, EStationVerb::BuySheep) && UseBarn(Context, EStationVerb::BuyFeed));
			TestEq(*this, TEXT("Paid"), Test.Farmer->GetMoney(), 5000 - BarnStation::BarnPrice - BarnStation::CowPrice - BarnStation::SheepPrice - 30);
			TestFalse(TEXT("No milk yet"), UseBarn(Context, EStationVerb::TakeMilk));

			Context.Animals->Change([](FAnimalYard& InOutYard) { InOutYard.Milk = 7; InOutYard.Herd[1].Wool = 2; return true; });
			TestTrue(TEXT("Collected"), UseBarn(Context, EStationVerb::TakeMilk) && UseBarn(Context, EStationVerb::ShearSheep));
			TestEq(*this, TEXT("Milk"), Test.Farmer->GetInventory().Count(HerdGoods(UCraftBook::MilkId)), 7);
			TestEq(*this, TEXT("Wool"), Test.Farmer->GetInventory().Count(HerdGoods(UCraftBook::WoolId)), 2);
			TestTrue(TEXT("Nothing left"), Yard.Milk == 0 && Yard.GetWool() == 0);
		});
	});

	Describe("Saving", [this]()
	{
		It("keeps the herd, and an older save has no barn", [this]()
		{
			FFarmerTestWorld Test;
			Test.World->GetSubsystem<UTileWorldSubsystem>()->SetGrid(MakeGrid({ TEXT("GG") }));
			auto* Animals = Test.World->GetSubsystem<UAnimalSubsystem>();
			auto* Save = Test.World->GetSubsystem<UFarmSaveSubsystem>();
			Animals->Change([](FAnimalYard& InOutYard)
			{
				InOutYard = MakeBarn(EHerdKind::Sheep, 64);
				InOutYard.Milk = 5;
				InOutYard.Herd[0].Wool = 2;
				InOutYard.Herd[0].LastShornDay = 4;
				InOutYard.Herd[0].HungryNights = 1;
				return true;
			});
			auto* Saved = NewObject<UFarmSaveGame>();
			Save->Capture(*Saved);
			Animals->Restore(FAnimalYard());
			FString Error;
			if (!TestTrue(TEXT("Loaded"), Save->Apply(*Saved, &Error))) AddError(Error);

			const auto& Yard = Animals->GetYard();
			if (!TestEqual(TEXT("Herd"), Yard.Herd.Num(), 1)) return;
			const auto& Sheep = Yard.Herd[0];
			TestTrue(TEXT("The same sheep"), Sheep.Kind == EHerdKind::Sheep && Sheep.Happiness == 64 && Sheep.Wool == 2 && Sheep.LastShornDay == 4 && Sheep.HungryNights == 1);
			TestTrue(TEXT("Barn and milk"), Yard.bBarnBuilt && Yard.Milk == 5);

			Saved->Yard = FAnimalYard();
			Save->Apply(*Saved);
			TestTrue(TEXT("No barn"), !Animals->GetYard().bBarnBuilt && Animals->GetYard().Herd.IsEmpty());
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
