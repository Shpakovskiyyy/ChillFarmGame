// Smithy orders acceptance: one test per example that must hold, with exactly these numbers.
// No world needed: FSmithyOrders is created by hand, like the other Farmer rule holders.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "FarmTool.h"
#include "SmithyOrders.h"
#include "ToolWear.h"
#include "Wallet.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FFarmlandSmithyOrdersSpec, "ChillFarmGame.Farmer.SmithyOrders", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FFarmlandSmithyOrdersSpec)

void FFarmlandSmithyOrdersSpec::Define()
{
	Describe("Tool upgrades", [this]()
	{
		It("orders a level 0 tool on day 1 hour 10, pays 500, and collects it on day 2", [this]()
		{
			FSmithyOrders Orders;
			FWallet Wallet; Wallet.Gold = 1000;

			TestTrue(TEXT("Order succeeds"), Orders.Order(EFarmTool::Hoe, 0, 1, 10.f, Wallet));
			TestEq(*this, TEXT("Gold is 500 after the order"), Wallet.Gold, 500);
			TestTrue(TEXT("An order is pending"), Orders.HasPendingOrder());
			TestEq(*this, TEXT("Due day is 2"), Orders.GetDueDay(), 2);

			auto CollectedTool = EFarmTool::Hand;
			int32 CollectedLevel = -1;
			TestFalse(TEXT("Collect on the order day fails"), Orders.Collect(1, 10.f, CollectedTool, CollectedLevel));
			TestTrue(TEXT("Collect on day 2 succeeds"), Orders.Collect(2, 10.f, CollectedTool, CollectedLevel));
			TestEq(*this, TEXT("Collected tool"), CollectedTool, EFarmTool::Hoe);
			TestEq(*this, TEXT("Collected level"), CollectedLevel, 1);
			TestFalse(TEXT("A second collect fails"), Orders.Collect(2, 10.f, CollectedTool, CollectedLevel));
		});

		It("refuses the level 1 order without the gold, and takes it with 1500", [this]()
		{
			FSmithyOrders Orders;
			FWallet Wallet; Wallet.Gold = 1000;

			TestFalse(TEXT("Level 1 order without the gold fails"), Orders.Order(EFarmTool::Hoe, 1, 1, 10.f, Wallet));
			TestEq(*this, TEXT("Gold is unchanged"), Wallet.Gold, 1000);
			TestFalse(TEXT("Nothing is pending"), Orders.HasPendingOrder());

			Wallet.Earn(500);
			TestTrue(TEXT("Level 1 order with the gold succeeds"), Orders.Order(EFarmTool::Hoe, 1, 1, 10.f, Wallet));
			TestEq(*this, TEXT("Gold is 0 after the order"), Wallet.Gold, 0);
			TestEq(*this, TEXT("Due day is 3"), Orders.GetDueDay(), 3);
		});

		It("orders level 2 due on day 4, and a level 0 order on day 6 moves past the closed weekday", [this]()
		{
			FSmithyOrders Orders;
			FWallet Wallet; Wallet.Gold = 4000;

			TestTrue(TEXT("Level 2 order succeeds"), Orders.Order(EFarmTool::Hoe, 2, 1, 10.f, Wallet));
			TestEq(*this, TEXT("Due day is 4"), Orders.GetDueDay(), 4);

			FSmithyOrders WeekendOrders;
			FWallet WeekendWallet; WeekendWallet.Gold = 500;

			TestTrue(TEXT("Level 0 order on day 6 succeeds"), WeekendOrders.Order(EFarmTool::Hoe, 0, 6, 10.f, WeekendWallet));
			TestEq(*this, TEXT("Due day is 8, not 7"), WeekendOrders.GetDueDay(), 8);
		});

		It("refuses the top level and a second order while one is pending", [this]()
		{
			FSmithyOrders Orders;
			FWallet Wallet; Wallet.Gold = 4500;

			TestFalse(TEXT("Level 3 order fails"), Orders.Order(EFarmTool::Hoe, 3, 1, 10.f, Wallet));
			TestEq(*this, TEXT("Gold is unchanged"), Wallet.Gold, 4500);
			TestFalse(TEXT("Nothing is pending"), Orders.HasPendingOrder());

			TestTrue(TEXT("Level 0 order succeeds"), Orders.Order(EFarmTool::Hoe, 0, 1, 10.f, Wallet));
			TestEq(*this, TEXT("Gold is 4000 after the order"), Wallet.Gold, 4000);
			TestFalse(TEXT("A second order while one is pending fails"), Orders.Order(EFarmTool::Hoe, 0, 1, 10.f, Wallet));
			TestEq(*this, TEXT("Gold is unchanged"), Wallet.Gold, 4000);
		});
	});

	Describe("Repairs", [this]()
	{
		It("repairs a used tool for 50 on an open day, and refuses on the closed day and when full", [this]()
		{
			FSmithyOrders Orders;
			FWallet Wallet; Wallet.Gold = 500;
			FToolWear Wear(100);
			for (int32 Use = 0; Use < 5; ++Use) Wear.Use();

			TestTrue(TEXT("Repair on day 1 succeeds"), Orders.Repair(Wear, 1, 10.f, Wallet));
			TestEq(*this, TEXT("Gold paid 50"), Wallet.Gold, 450);
			TestEq(*this, TEXT("Durability is full"), Wear.Durability, 100);

			FToolWear Worn(100);
			for (int32 Use = 0; Use < 5; ++Use) Worn.Use();
			TestFalse(TEXT("Repair on day 7 (closed) fails"), Orders.Repair(Worn, 7, 10.f, Wallet));
			TestEq(*this, TEXT("Closed shop leaves the wear alone"), Worn.Durability, 95);
			TestEq(*this, TEXT("Gold is unchanged"), Wallet.Gold, 450);
			TestEq(*this, TEXT("Durability is unchanged"), Wear.Durability, 100);

			TestFalse(TEXT("A full tool fails to repair"), Orders.Repair(Wear, 2, 10.f, Wallet));
			TestEq(*this, TEXT("Gold is unchanged"), Wallet.Gold, 450);
		});
	});

	Describe("Save and load", [this]()
	{
		It("keeps the pending order across save and load", [this]()
		{
			FSmithyOrders Orders;
			FWallet Wallet; Wallet.Gold = 1000;
			TestTrue(TEXT("Order succeeds"), Orders.Order(EFarmTool::Hoe, 0, 1, 10.f, Wallet));
			const auto Saved = Orders.MakeSave();

			FSmithyOrders Loaded;
			Loaded.LoadSave(Saved);
			TestTrue(TEXT("The order is still pending"), Loaded.HasPendingOrder());
			TestEq(*this, TEXT("Due day is 2"), Loaded.GetDueDay(), 2);
			TestFalse(TEXT("A new order on the loaded one fails"), Loaded.Order(EFarmTool::Hoe, 0, 1, 10.f, Wallet));
			TestEq(*this, TEXT("Gold is unchanged"), Wallet.Gold, 500);

			auto CollectedTool = EFarmTool::Hand;
			int32 CollectedLevel = -1;
			TestTrue(TEXT("The loaded order collects on day 2"), Loaded.Collect(2, 10.f, CollectedTool, CollectedLevel));
			TestEq(*this, TEXT("Loaded tool"), CollectedTool, EFarmTool::Hoe);
			TestEq(*this, TEXT("Collected level"), CollectedLevel, 1);
			TestFalse(TEXT("A second collect fails"), Loaded.Collect(2, 10.f, CollectedTool, CollectedLevel));
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
