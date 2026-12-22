#pragma once

#include "CoreMinimal.h"
#include "Wallet.h"
#include "Earnings.h"

// What one night did to the accounts. Returned by FFarmAccounts::RunNight.
struct CHILLFARMGAME_API FAccountsNight
{
	int32 Interest = 0;
	int32 NewMilestones = 0;
};

// All the farmer's money in one place: the wallet, savings, loan debt and the earnings ledger.
// Every move between them is one of its functions, and each move does all of its work or none.
// It knows no world, actor or ability system; UFarmerComponent owns one.
struct CHILLFARMGAME_API FFarmAccounts
{
	// The tax never takes the wallet below this, while the wallet is above it.
	static constexpr int32 TaxFloorGold = 100;

	FWallet Wallet;
	int32 Savings = 0;
	int32 Debt = 0;
	FEarningsLedger Ledger;

	// Moves gold from the wallet to savings. Fails (false, nothing changes) for an amount of 0 or
	// less, more than the wallet holds, or if savings would pass FWallet::GoldCap.
	bool Deposit(int32 InAmount);

	// Moves gold from savings to the wallet. Fails for an amount of 0 or less, more than the
	// savings, or if the wallet would pass FWallet::GoldCap.
	bool Withdraw(int32 InAmount);

	// Takes a Loan::Borrow into the wallet. Fails (nothing changes) when the loan does not go
	// through or the wallet would pass FWallet::GoldCap.
	bool Borrow(int32 InAmount);

	// Pays back the smallest of the amount, the debt and the wallet's gold; returns what was paid.
	int32 Repay(int32 InAmount);

	// What one night did. InDay is the day that is ending. A payout above 0 goes to the wallet and
	// to the ledger under InDay; savings earn interest only while there is no debt; NewMilestones
	// counts the milestone thresholds the payout reached. No tax here.
	FAccountsNight RunNight(int32 InDay, int32 InPayout);

	// The season tax on the ledger's last 28 days, ending on InDay. It takes from the wallet but
	// never below TaxFloorGold, then from savings down to 0; the rest is forgiven and never
	// becomes debt. Returns what was paid. InDay is the caller's to decide.
	int32 PayTax(int32 InDay);

	// What was earned in InDay's season, up to and including that day.
	int32 GetSeasonIncome(int32 InDay) const;

	// The tax on that income plus InExtra that is not in the ledger yet. On the season's last day it is what
	// PayTax asks for, before it forgives anything.
	int32 GetTaxSoFar(int32 InDay, int32 InExtra = 0) const;
};
