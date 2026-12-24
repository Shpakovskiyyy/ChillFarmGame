#include "CraftBook.h"
#include "DayCycleSubsystem.h"
#include "FarmerTestWorld.h"
#include "ItemType.h"
#include "MarketSubsystem.h"
#include "MineSubsystem.h"
#include "ShippingSubsystem.h"
#include "TileTestUtils.h"

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FMineAndMarketSpec, "ChillFarmGame.Farming.MineAndMarket", SpecFlags)
END_DEFINE_SPEC(FMineAndMarketSpec)

void FMineAndMarketSpec::Define()
{
	Describe("The mine", [this]()
	{
		It("breaks a rock after the hits it says, and saves it", [this]()
		{
			FFarmerTestWorld Test;
			auto* Mine = Test.World->GetSubsystem<UMineSubsystem>();
			if (!TestNotNull(TEXT("Mine"), Mine)) return;
			Mine->SetEntrance(FIntPoint(3, 4));

			const auto Hits = Mine->GetHitsLeft(0, 0);
			for (int32 Hit = 1; Hit < Hits; ++Hit) TestFalse(TEXT("Not yet"), Mine->Strike(0, 0));
			TestTrue(TEXT("Breaks"), Mine->Strike(0, 0));
			TestFalse(TEXT("Only once"), Mine->Strike(0, 0));

			const auto Saved = Mine->GetSaved();
			Mine->Restore(Saved);
			TestTrue(TEXT("Still broken"), Mine->GetRocks()[0].bBroken);
			TestEq(*this, TEXT("Entrance"), Mine->GetSaved().Entrance, FIntPoint(3, 4));
		});

		It("has clay once a day and new rocks in the morning", [this]()
		{
			FFarmerTestWorld Test;
			auto* Mine = Test.World->GetSubsystem<UMineSubsystem>();
			auto* DayCycle = Test.World->GetSubsystem<UDayCycleSubsystem>();
			if (!TestNotNull(TEXT("Mine"), Mine) || !TestNotNull(TEXT("Day cycle"), DayCycle)) return;
			Mine->SetEntrance(FIntPoint(3, 4));

			TestTrue(TEXT("Clay"), Mine->DigClay(0) > 0);
			TestEq(*this, TEXT("No more today"), Mine->DigClay(0), 0);
			while (!Mine->Strike(0, 0)) {}

			DayCycle->RestoreTime(DayCycle->GetDay() + 1, 0.f);
			TestTrue(TEXT("Clay again"), Mine->HasClay());
			TestFalse(TEXT("Whole again"), Mine->GetRocks()[0].bBroken);
			TestEq(*this, TEXT("The entrance stays"), Mine->GetSaved().Entrance, FIntPoint(3, 4));
		});
	});

	Describe("The market stall", [this]()
	{
		It("adds to what the shipping bin brings while it is rented", [this]()
		{
			FFarmerTestWorld Test;
			auto* Market = Test.World->GetSubsystem<UMarketSubsystem>();
			auto* Shipping = Test.World->GetSubsystem<UShippingSubsystem>();
			const auto* Cloth = UCraftBook::Get().FindItem(UCraftBook::ClothId);
			if (!TestNotNull(TEXT("Market"), Market) || !TestNotNull(TEXT("Shipping"), Shipping) || !TestNotNull(TEXT("Cloth"), Cloth)) return;

			FFarmInventory Bin;
			Bin.Add(FItemKey::OfGoods(Cloth), 1);
			Shipping->Restore(Bin, FFarmInventory(), 0);
			const auto Before = Shipping->GetBinValue();
			Market->Rent(1);
			const auto Payout = Shipping->SellAll();
			TestEq(*this, TEXT("Bonus"), Payout.StallBonus, Cloth->SellPrice * MarketDay::StallBonusPercent / 100);
			TestEq(*this, TEXT("In the total"), Payout.Total, Before + Payout.StallBonus);
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
