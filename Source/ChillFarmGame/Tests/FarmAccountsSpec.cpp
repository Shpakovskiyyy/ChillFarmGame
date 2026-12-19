// One struct that holds all the farmer money: wallet, savings, debt, ledger, and the night and the
// tax that move between them. One test per example the design lists.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "FarmAccounts.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FFarmAccountsSpec, "ChillFarmGame.Farmer.FarmAccounts", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FFarmAccountsSpec)

void FFarmAccountsSpec::Define()
{
	Describe("RunNight and PayTax", [this]()
	{
		It("ends the season: payout, interest, milestones and tax", [this]()
		{
			FFarmAccounts Accounts;
			Accounts.Wallet.Earn(500);
			Accounts.Savings = 2000;
			Accounts.Ledger.Add(5, 2000);

			const auto Night = Accounts.RunNight(28, 720);
			TestEq(*this, TEXT("Wallet after payout"), Accounts.Wallet.Gold, 1220);
			TestEq(*this, TEXT("Savings after interest"), Accounts.Savings, 2020);
			TestEq(*this, TEXT("Interest"), Night.Interest, 20);
			TestEq(*this, TEXT("NewMilestones"), Night.NewMilestones, 0);

			TestEq(*this, TEXT("Tax"), Accounts.PayTax(28), 172);
			TestEq(*this, TEXT("Wallet after tax"), Accounts.Wallet.Gold, 1048);
		});

		It("stops interest while there is debt", [this]()
		{
			FFarmAccounts Accounts;
			Accounts.Savings = 2000;
			Accounts.Debt = 500;

			const auto Night = Accounts.RunNight(3, 0);
			TestEq(*this, TEXT("Savings unchanged"), Accounts.Savings, 2000);
			TestEq(*this, TEXT("Interest"), Night.Interest, 0);
			TestEq(*this, TEXT("Ledger empty"), Accounts.Ledger.TotalBetween(1, 100), 0);
		});

		It("caps the daily interest on savings", [this]()
		{
			FFarmAccounts Accounts;
			Accounts.Savings = 10000;

			const auto Night = Accounts.RunNight(1, 0);
			TestEq(*this, TEXT("Savings"), Accounts.Savings, 10050);
			TestEq(*this, TEXT("Interest"), Night.Interest, 50);
		});

		It("counts the milestones a payout reaches", [this]()
		{
			{
				FFarmAccounts Accounts;
				const auto Night = Accounts.RunNight(1, 1200);
				TestEq(*this, TEXT("One threshold at 1200"), Night.NewMilestones, 1);
			}
			{
				FFarmAccounts Accounts;
				const auto Night = Accounts.RunNight(1, 6000);
				TestEq(*this, TEXT("Two thresholds at 6000"), Night.NewMilestones, 2);
			}
		});

		It("takes the tax from savings and forgives the rest", [this]()
		{
			FFarmAccounts Accounts;
			Accounts.Wallet.Earn(150);
			Accounts.Savings = 100;
			Accounts.Ledger.Add(10, 6000);

			TestEq(*this, TEXT("Tax paid"), Accounts.PayTax(28), 150);
			TestEq(*this, TEXT("Wallet at the floor"), Accounts.Wallet.Gold, 100);
			TestEq(*this, TEXT("Savings drained"), Accounts.Savings, 0);
			TestEq(*this, TEXT("Debt stays 0"), Accounts.Debt, 0);
		});

		It("leaves a poor wallet everything", [this]()
		{
			FFarmAccounts Accounts;
			Accounts.Wallet.Earn(60);
			Accounts.Ledger.Add(10, 6000);

			TestEq(*this, TEXT("Tax paid"), Accounts.PayTax(28), 0);
			TestEq(*this, TEXT("Wallet unchanged"), Accounts.Wallet.Gold, 60);
		});

		It("taxes only the last 28 days", [this]()
		{
			FFarmAccounts Accounts;
			Accounts.Wallet.Earn(1000);
			Accounts.Ledger.Add(28, 6000);

			TestEq(*this, TEXT("Tax paid"), Accounts.PayTax(56), 0);
			TestEq(*this, TEXT("Wallet unchanged"), Accounts.Wallet.Gold, 1000);
		});
	});

	Describe("Deposit and Withdraw", [this]()
	{
		It("moves money between wallet and savings, all or nothing", [this]()
		{
			FFarmAccounts Accounts;
			Accounts.Wallet.Earn(500);

			TestTrue(TEXT("Deposit 100"), Accounts.Deposit(100));
			TestEq(*this, TEXT("Wallet"), Accounts.Wallet.Gold, 400);
			TestEq(*this, TEXT("Savings"), Accounts.Savings, 100);

			TestFalse(TEXT("Deposit more than the wallet holds"), Accounts.Deposit(401));
			TestFalse(TEXT("Withdraw more than the savings"), Accounts.Withdraw(101));
			TestEq(*this, TEXT("Wallet unchanged"), Accounts.Wallet.Gold, 400);
			TestEq(*this, TEXT("Savings unchanged"), Accounts.Savings, 100);
		});
	});

	Describe("Borrow and Repay", [this]()
	{
		It("borrows against a debt and pays it back", [this]()
		{
			FFarmAccounts Accounts;

			TestTrue(TEXT("Borrow 5000"), Accounts.Borrow(5000));
			TestEq(*this, TEXT("Wallet"), Accounts.Wallet.Gold, 5000);
			TestEq(*this, TEXT("Debt with interest"), Accounts.Debt, 5500);

			TestFalse(TEXT("Borrow again with a debt"), Accounts.Borrow(100));

			TestEq(*this, TEXT("Repaid"), Accounts.Repay(6000), 5000);
			TestEq(*this, TEXT("Wallet empty"), Accounts.Wallet.Gold, 0);
			TestEq(*this, TEXT("Debt left"), Accounts.Debt, 500);
		});
	});
}

#endif
