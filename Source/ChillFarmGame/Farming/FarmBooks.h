#pragma once

#include "CoreMinimal.h"
#include "Earnings.h"
#include "Wallet.h"

#include "FarmBooks.generated.h"

// Tunables of the farm's books that are not rules of their own: how long a tax period is.
namespace FarmBooksRules
{
	// The number of days whose earnings are taxed together, on the period's last day.
	inline constexpr int32 TaxPeriodDays = 28;
}

// The saved farm books. Plain tagged properties, so future fields leave older saves loadable;
// wiring into UFarmSaveGame is out of scope here.
USTRUCT()
struct CHILLFARMGAME_API FFarmBooksSave
{
	GENERATED_BODY()

	UPROPERTY()
	int32 BankBalance = 0;

	UPROPERTY()
	int32 LoanDebt = 0;

	UPROPERTY()
	int32 TaxOwed = 0;

	// The earnings ledger as day -> amount.
	UPROPERTY()
	TMap<int32, int32> Earnings;
};

// The farm's money beyond the wallet: bank, loan, the season's earnings, the tax owed.
// Pure state, like FWallet: it changes only through its own methods, which call the existing
// rule namespaces (Savings, Loan, IncomeTax, Insurance) rather than copying their numbers.
struct CHILLFARMGAME_API FFarmBooks
{
	int32 BankBalance = 0;
	int32 LoanDebt = 0;
	int32 TaxOwed = 0;
	FEarningsLedger Earnings;

	// Wallet to bank. Transfers require a positive amount, enough gold and room for the whole amount.
	bool Deposit(int32 InAmount, FWallet& InOutWallet);

	// Bank to wallet. A refused transfer leaves both balances alone.
	bool Withdraw(int32 InAmount, FWallet& InOutWallet);

	// One night: record the day's earnings, one day of bank interest, and on a day that is a
	// multiple of the tax period, the tax on that period's earnings added to TaxOwed.
	void EndDay(int32 InDay, int32 InEarned);

	// The full loan must fit in the wallet. Repay returns what was paid.
	bool Borrow(int32 InAmount, FWallet& InOutWallet);
	int32 Repay(int32 InAmount, FWallet& InOutWallet);

	// Pays as much of TaxOwed as the wallet has; returns what was paid.
	int32 PayTax(FWallet& InOutWallet);

	// Returns only the gold credited to the wallet, up to its cap.
	int32 ClaimStorm(int32 InLoss, bool bInInsured, FWallet& InOutWallet);

	void Capture(FFarmBooksSave& OutSave) const;
	void Apply(const FFarmBooksSave& InSave);
};
