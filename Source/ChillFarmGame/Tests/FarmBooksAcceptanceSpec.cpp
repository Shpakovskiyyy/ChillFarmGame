// The farm's books: bank, loan, tax and storm claims (FFarmBooks). One It per example from the
// task, plus the refusal paths. No world, no assets: FFarmBooks is pure state.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "FarmBooks.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FFarmBooksAcceptanceSpec, "ChillFarmGame.Farming.FarmBooks", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FFarmBooksAcceptanceSpec)

void FFarmBooksAcceptanceSpec::Define()
{
	Describe("Deposit and Withdraw", [this]()
	{
		It("moves gold one way, and refuses 0, less and more than there is", [this]()
		{
			FFarmBooks Books;
			FWallet Wallet;
			Wallet.Earn(1000);
			TestTrue(TEXT("Deposit 1000"), Books.Deposit(1000, Wallet));
			TestEq(*this, TEXT("Bank after Deposit"), Books.BankBalance, 1000);
			TestEq(*this, TEXT("Wallet after Deposit"), Wallet.Gold, 0);
			TestFalse(TEXT("Deposit(0)"), Books.Deposit(0, Wallet));
			TestFalse(TEXT("Deposit(-5)"), Books.Deposit(-5, Wallet));
			TestFalse(TEXT("Deposit past the wallet"), Books.Deposit(1, Wallet));
			TestEq(*this, TEXT("Bank after failed deposits"), Books.BankBalance, 1000);

			TestTrue(TEXT("Withdraw 400"), Books.Withdraw(400, Wallet));
			TestEq(*this, TEXT("Bank after Withdraw"), Books.BankBalance, 600);
			TestEq(*this, TEXT("Wallet after Withdraw"), Wallet.Gold, 400);
			TestFalse(TEXT("Withdraw(0)"), Books.Withdraw(0, Wallet));
			TestFalse(TEXT("Withdraw(-1)"), Books.Withdraw(-1, Wallet));
			TestFalse(TEXT("Withdraw past the bank"), Books.Withdraw(601, Wallet));
			TestEq(*this, TEXT("Bank after failed withdrawals"), Books.BankBalance, 600);
			TestEq(*this, TEXT("Wallet after failed withdrawals"), Wallet.Gold, 400);
		});
	});

	Describe("Balance limits", [this]()
	{
		It("refuses a withdrawal or loan that would lose gold", [this]()
		{
			FFarmBooks Books;
			Books.BankBalance = 100;
			FWallet Wallet;
			Wallet.Earn(FWallet::GoldCap);
			TestFalse(TEXT("Full wallet"), Books.Withdraw(1, Wallet));
			TestEq(*this, TEXT("Deposit intact"), Books.BankBalance, 100);
			TestEq(*this, TEXT("Still full"), Wallet.Gold, FWallet::GoldCap);

			Wallet.Spend(10);
			TestFalse(TEXT("No partial withdrawal"), Books.Withdraw(11, Wallet));
			TestFalse(TEXT("No partial loan"), Books.Borrow(11, Wallet));
			TestEq(*this, TEXT("Bank unchanged"), Books.BankBalance, 100);
			TestEq(*this, TEXT("No debt"), Books.LoanDebt, 0);
			TestEq(*this, TEXT("No credit"), Wallet.Gold, FWallet::GoldCap - 10);
			TestTrue(TEXT("Exact fit"), Books.Borrow(10, Wallet));
			TestEq(*this, TEXT("Full wallet after loan"), Wallet.Gold, FWallet::GoldCap);
			TestEq(*this, TEXT("Debt includes interest"), Books.LoanDebt, 11);
		});

		It("refuses overflowing deposits and interest without wrapping the bank", [this]()
		{
			FFarmBooks Books;
			Books.BankBalance = MAX_int32 - 1;
			FWallet Wallet;
			Wallet.Earn(2);
			TestFalse(TEXT("Deposit would overflow"), Books.Deposit(2, Wallet));
			TestEq(*this, TEXT("Wallet unchanged"), Wallet.Gold, 2);
			TestEq(*this, TEXT("Bank unchanged"), Books.BankBalance, MAX_int32 - 1);
			Books.EndDay(1, 0);
			TestEq(*this, TEXT("No partial interest"), Books.BankBalance, MAX_int32 - 1);
			TestTrue(TEXT("Exact fit"), Books.Deposit(1, Wallet));
			TestEq(*this, TEXT("Full bank"), Books.BankBalance, MAX_int32);
			TestEq(*this, TEXT("One gold spent"), Wallet.Gold, 1);
		});

		It("reports only the storm payment that fits in the wallet", [this]()
		{
			FFarmBooks Books;
			FWallet Wallet;
			Wallet.Earn(FWallet::GoldCap - 10);
			TestEq(*this, TEXT("Room for ten"), Books.ClaimStorm(1000, true, Wallet), 10);
			TestEq(*this, TEXT("Full"), Wallet.Gold, FWallet::GoldCap);
			TestEq(*this, TEXT("No room"), Books.ClaimStorm(1000, true, Wallet), 0);
			TestEq(*this, TEXT("Still full"), Wallet.Gold, FWallet::GoldCap);
		});
	});

	Describe("EndDay", [this]()
	{
		It("adds one day of interest to the bank", [this]()
		{
			FFarmBooks Books;
			FWallet Wallet;
			Wallet.Earn(1000);
			Books.Deposit(1000, Wallet);
			Books.EndDay(1, 0);
			TestEq(*this, TEXT("Bank after one day"), Books.BankBalance, 1010);
			Books.EndDay(2, 0);
			TestEq(*this, TEXT("Bank after two days"), Books.BankBalance, 1020);
		});

		It("caps the day's interest", [this]()
		{
			FFarmBooks Books;
			FWallet Wallet;
			Wallet.Earn(6000);
			Books.Deposit(6000, Wallet);
			Books.EndDay(1, 0);
			TestEq(*this, TEXT("Capped bank"), Books.BankBalance, 6050);
		});

		It("taxes a full period on its last day, and not again next period", [this]()
		{
			FFarmBooks Books;
			Books.EndDay(5, 2000);
			for (int32 Day = 6; Day <= 27; ++Day) Books.EndDay(Day, 0);
			TestEq(*this, TEXT("No tax before the period ends"), Books.TaxOwed, 0);
			Books.EndDay(28, 0);
			TestEq(*this, TEXT("Tax after day 28"), Books.TaxOwed, 100);
			for (int32 Day = 29; Day <= 56; ++Day) Books.EndDay(Day, 0);
			TestEq(*this, TEXT("Day 56 adds nothing"), Books.TaxOwed, 100);
		});

		It("taxes the higher slice at the higher rate", [this]()
		{
			FFarmBooks Books;
			Books.EndDay(5, 6000);
			for (int32 Day = 6; Day <= 28; ++Day) Books.EndDay(Day, 0);
			TestEq(*this, TEXT("Tax on 6000"), Books.TaxOwed, 600);
		});

		It("taxes nothing for a day below 1", [this]()
		{
			FFarmBooks Books;
			Books.EndDay(0, 6000);
			Books.EndDay(-28, 6000);
			TestEq(*this, TEXT("No tax on days below 1"), Books.TaxOwed, 0);
		});
	});

	Describe("Borrow and Repay", [this]()
	{
		It("borrows once and repays against the debt", [this]()
		{
			FFarmBooks Books;
			FWallet Wallet;
			TestTrue(TEXT("Borrow 1000"), Books.Borrow(1000, Wallet));
			TestEq(*this, TEXT("Wallet after Borrow"), Wallet.Gold, 1000);
			TestEq(*this, TEXT("Debt after Borrow"), Books.LoanDebt, 1100);
			TestFalse(TEXT("A second Borrow"), Books.Borrow(1000, Wallet));
			TestEq(*this, TEXT("Wallet after failed Borrow"), Wallet.Gold, 1000);
			TestEq(*this, TEXT("Debt after failed Borrow"), Books.LoanDebt, 1100);
			TestEq(*this, TEXT("Repay 500"), Books.Repay(500, Wallet), 500);
			TestEq(*this, TEXT("Debt after Repay"), Books.LoanDebt, 600);
			TestEq(*this, TEXT("Wallet after Repay"), Wallet.Gold, 500);
		});
	});

	Describe("PayTax", [this]()
	{
		It("pays what the wallet can afford", [this]()
		{
			FFarmBooks Books;
			Books.TaxOwed = 100;
			FWallet Wallet;
			Wallet.Earn(40);
			TestEq(*this, TEXT("PayTax pays the gold"), Books.PayTax(Wallet), 40);
			TestEq(*this, TEXT("TaxOwed left"), Books.TaxOwed, 60);
			TestEq(*this, TEXT("Wallet after PayTax"), Wallet.Gold, 0);
		});

		It("pays nothing when there is no tax and no gold", [this]()
		{
			FFarmBooks Books;
			FWallet Wallet;
			TestEq(*this, TEXT("No tax owed"), Books.PayTax(Wallet), 0);
			Books.TaxOwed = 100;
			TestEq(*this, TEXT("No gold to pay with"), Books.PayTax(Wallet), 0);
			TestEq(*this, TEXT("TaxOwed unchanged"), Books.TaxOwed, 100);
			TestEq(*this, TEXT("Wallet unchanged"), Wallet.Gold, 0);
		});
	});

	Describe("ClaimStorm", [this]()
	{
		It("pays the policy: share, cap, and nothing uninsured", [this]()
		{
			FFarmBooks Books;
			FWallet Wallet;
			TestEq(*this, TEXT("Insured 1000"), Books.ClaimStorm(1000, true, Wallet), 800);
			TestEq(*this, TEXT("Wallet after first claim"), Wallet.Gold, 800);
			TestEq(*this, TEXT("Insured 5000"), Books.ClaimStorm(5000, true, Wallet), 2000);
			TestEq(*this, TEXT("Wallet after capped claim"), Wallet.Gold, 2800);
			TestEq(*this, TEXT("Uninsured"), Books.ClaimStorm(5000, false, Wallet), 0);
			TestEq(*this, TEXT("Wallet after uninsured claim"), Wallet.Gold, 2800);
		});
	});

	Describe("Save and load", [this]()
	{
		It("keeps bank, debt, tax and earnings", [this]()
		{
			FFarmBooks Books;
			FWallet Wallet;
			Wallet.Earn(7000);
			Books.Deposit(1000, Wallet);
			Books.Borrow(1000, Wallet);
			Books.Repay(400, Wallet);
			Books.EndDay(5, 2000);
			Books.EndDay(28, 0);

			FFarmBooksSave Save;
			Books.Capture(Save);
			const auto SaveCopy = Books;

			FFarmBooks Loaded;
			Loaded.Apply(Save);
			TestEq(*this, TEXT("Bank after load"), Loaded.BankBalance, SaveCopy.BankBalance);
			TestEq(*this, TEXT("Debt after load"), Loaded.LoanDebt, SaveCopy.LoanDebt);
			TestEq(*this, TEXT("Tax after load"), Loaded.TaxOwed, SaveCopy.TaxOwed);
			TestEq(*this, TEXT("Earnings after load"), Loaded.Earnings.TotalBetween(1, 28), SaveCopy.Earnings.TotalBetween(1, 28));

			// The loaded ledger still works: the next full period with earnings is taxed on top.
			Loaded.EndDay(29, 2000);
			for (int32 Day = 30; Day <= 56; ++Day) Loaded.EndDay(Day, 0);
			TestEq(*this, TEXT("Tax after a loaded period"), Loaded.TaxOwed, SaveCopy.TaxOwed + 100);
		});
	});
}

#endif
