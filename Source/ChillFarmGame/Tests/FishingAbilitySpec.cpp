// Casting the rod in a small world: what it costs, what ends it and what a catch brings.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "FarmerTestWorld.h"
#include "TileTestUtils.h"

#include "FarmItems.h"
#include "FarmSaveGame.h"
#include "FishingAbility.h"
#include "FishType.h"
#include "TileWorldSubsystem.h"

using namespace TileTestUtils;

namespace FishingAbilitySpecPrivate
{
	const FIntPoint WaterTile(1, 0);

	// A farmer on a plains shore with the rod in hand, and two kinds of fish that live there.
	struct FShore
	{
		FFarmerTestWorld Test;
		UFishType* Chub = NewObject<UFishType>();
		UFishType* Trout = NewObject<UFishType>();
		UFishingAbility* Rod = nullptr;
		TArray<FFishingNews> News;

		explicit FShore(std::initializer_list<const TCHAR*> InRows = { TEXT("GW") })
		{
			auto* Tiles = Test.World->GetSubsystem<UTileWorldSubsystem>();
			Tiles->SetGrid(MakeGrid(InRows));
			Test.Actor->SetRootComponent(NewObject<USceneComponent>(Test.Actor));
			Test.Actor->SetActorLocation(Tiles->GetLayout().TileCenter(FIntPoint(0, 0), 0));

			Chub->BiomeWeights.Add(EBiomeType::Plains, 80);
			Trout->BiomeWeights.Add(EBiomeType::Plains, 20);
			Trout->MinCm = 30;
			Trout->MaxCm = 48;

			Test.Farmer->SelectSlot(FFarmToolSlot::MakeTool(EFarmTool::Rod));
			Rod = UFishingAbility::Find(*Test.Farmer);
			if (Rod) Rod->OnNews.AddLambda([this](const FFishingNews& InNews) { News.Add(InNews); });
		}

		EFishingStart StartCast() const { return Rod->StartCast(WaterTile, TArray<const UFishType*>{ Chub, Trout }); }
	};
}

BEGIN_DEFINE_SPEC(FFishingAbilitySpec, "ChillFarmGame.Farming.FishingAbility", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FFishingAbilitySpec)

void FFishingAbilitySpec::Define()
{
	using namespace FishingAbilitySpecPrivate;

	It("catches a fish for one cast's energy", [this]()
	{
		FShore Shore;
		if (!TestNotNull(TEXT("The rod"), Shore.Rod)) return;
		const int32 Xp = Shore.Test.Farmer->GetXp();

		TestTrue(TEXT("Cast"), Shore.StartCast() == EFishingStart::Cast);
		TestEqual(TEXT("5 energy"), Shore.Test.Farmer->GetEnergy(), 95.f);
		TestTrue(TEXT("Not twice"), Shore.StartCast() == EFishingStart::Failed);

		// A roll of 0 always bites. Missed once, then caught.
		Shore.Rod->Step(2.f, 0.f);
		Shore.Rod->Step(1.25f, 0.f);
		Shore.Rod->Step(2.f, 0.f);
		TestTrue(TEXT("Pressed"), Shore.Rod->Press(0.9f, 0.9f));
		TestFalse(TEXT("The line is in"), Shore.Rod->Press(0.f, 0.f));

		if (!TestEq(*this, TEXT("News"), Shore.News.Num(), 4)) return;
		TestTrue(TEXT("Bite, missed, bite"), Shore.News[0].Kind == EFishingNews::Bite && Shore.News[1].Kind == EFishingNews::GotAway && Shore.News[2].Kind == EFishingNews::Bite);
		const auto& Caught = Shore.News[3];
		TestTrue(TEXT("A trout"), Caught.Kind == EFishingNews::Caught && Caught.Fish == Shore.Trout);
		TestEq(*this, TEXT("Size"), Caught.Cm, 44);
		TestTrue(TEXT("Biggest and a trophy"), Caught.bBiggest && Caught.bTrophy);
		TestEq(*this, TEXT("Carried"), Shore.Test.Farmer->GetInventory().Count(FItemKey::OfGoods(Shore.Trout)), 1);
		TestEq(*this, TEXT("Experience"), Shore.Test.Farmer->GetXp(), Xp + 3);
		TestEqual(TEXT("No more energy"), Shore.Test.Farmer->GetEnergy(), 95.f);
	});

	It("pulls the line in when the farmer walks off or takes another tool", [this]()
	{
		FShore Shore;
		if (!TestNotNull(TEXT("The rod"), Shore.Rod)) return;

		TestTrue(TEXT("First cast"), Shore.StartCast() == EFishingStart::Cast);
		Shore.Test.Actor->AddActorWorldOffset(FVector(0.0, 80.0, 0.0));
		Shore.Test.Advance(0.3f);
		TestFalse(TEXT("Walked off"), Shore.Rod->IsActive());

		// Back onto the map: 80 units is off this one tile.
		Shore.Test.Actor->AddActorWorldOffset(FVector(0.0, -80.0, 0.0));
		TestTrue(TEXT("Second cast"), Shore.StartCast() == EFishingStart::Cast);
		Shore.Test.Farmer->SelectSlot(FFarmToolSlot::MakeTool(EFarmTool::Hoe));
		Shore.Test.Advance(0.3f);
		TestFalse(TEXT("Another tool"), Shore.Rod->IsActive());
		if (!TestEq(*this, TEXT("Said so each time"), Shore.News.Num(), 2)) return;
		TestTrue(TEXT("Pulled in"), Shore.News[0].Kind == EFishingNews::PulledIn && Shore.News[1].Kind == EFishingNews::PulledIn);
	});

	It("refuses without water, fish or energy, and takes nothing", [this]()
	{
		FShore Shore;
		if (!TestNotNull(TEXT("The rod"), Shore.Rod)) return;

		TestTrue(TEXT("Grass"), Shore.Rod->StartCast(FIntPoint(0, 0), TArray<const UFishType*>{ Shore.Chub }) == EFishingStart::NotWater);
		Shore.Chub->BiomeWeights.Reset();
		Shore.Chub->BiomeWeights.Add(EBiomeType::Desert, 100);
		TestTrue(TEXT("No fish at this shore"), Shore.Rod->StartCast(WaterTile, TArray<const UFishType*>{ Shore.Chub }) == EFishingStart::NoFish);
		TestEqual(TEXT("Free"), Shore.Test.Farmer->GetEnergy(), 100.f);

		Shore.Test.Farmer->ChangeEnergy(-96.f);
		TestTrue(TEXT("Too tired"), Shore.StartCast() == EFishingStart::TooTired);
		TestEqual(TEXT("Nothing taken"), Shore.Test.Farmer->GetEnergy(), 4.f);
	});

	It("saves the fish log", [this]()
	{
		// The class default object resolves from its path, like an asset would.
		const auto& Fish = *GetDefault<UFishType>();
		FFarmerTestWorld Test;
		TestTrue(TEXT("First"), Test.Farmer->AddCatch(Fish, 25));
		TestFalse(TEXT("Smaller"), Test.Farmer->AddCatch(Fish, 21));

		FSavedFarmer Saved;
		Test.Farmer->CaptureTo(Saved);
		FFarmerTestWorld Loaded;
		Loaded.Farmer->RestoreFrom(Saved);
		const auto* Entry = Loaded.Farmer->GetFishLog().Find(FSoftObjectPath(&Fish));
		if (!TestNotNull(TEXT("Entry"), Entry)) return;
		TestEq(*this, TEXT("Count"), Entry->Count, 2);
		TestEq(*this, TEXT("Biggest"), Entry->BiggestCm, 25);
	});

	It("has its fish assets with the planned numbers", [this]()
	{
		const auto Fish = FarmItems::GetFish();
		if (!TestEq(*this, TEXT("Chub and trout"), Fish.Num(), 2)) return;
		TestEq(*this, TEXT("Chub on plains"), Fish[0]->GetBiteWeight(EBiomeType::Plains), 80);
		TestEq(*this, TEXT("Trout in mountains"), Fish[1]->GetBiteWeight(EBiomeType::Mountains), 80);
		TestEq(*this, TEXT("No trout in the desert"), Fish[1]->GetBiteWeight(EBiomeType::Desert), 0);
		TestEq(*this, TEXT("Prices"), Fish[0]->SellPrice + Fish[1]->SellPrice, 23);
	});
}

#endif
