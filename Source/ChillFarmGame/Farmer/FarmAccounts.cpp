#include "FarmAccounts.h"

#include "Earnings.h"
#include "FarmCalendar.h"
#include "IncomeTax.h"
#include "Loan.h"
#include "Milestones.h"
#include "Savings.h"
#include "Wallet.h"

namespace
{
	// How many days the season tax covers, the last day included.
	constexpr int32 TaxWindowDays = 28;
}

bool FFarmAccounts::Deposit(int32 InAmount)
{
	if (InAmount <= 0) return false;
	if (InAmount > Wallet.Gold) return false;
	if (Savings + InAmount > FWallet::GoldCap) return false;

	if (!Wallet.Spend(InAmount)) return false;
	Savings += InAmount;
	return true;
}

bool FFarmAccounts::Withdraw(int32 InAmount)
{
	if (InAmount <= 0) return false;
	if (InAmount > Savings) return false;
	if (Wallet.Gold + InAmount > FWallet::GoldCap) return false;

	Savings -= InAmount;
	Wallet.Earn(InAmount);
	return true;
}

bool FFarmAccounts::Borrow(int32 InAmount)
{
	auto Money = 0;
	int32 DebtCopy = Debt;
	if (!Loan::Borrow(DebtCopy, Money, InAmount)) return false;

	// The loan went through on copies; commit only when the wallet would stay within its cap.
	if (Wallet.Gold + InAmount > FWallet::GoldCap) return false;

	Debt = DebtCopy;
	Wallet.Earn(InAmount);
	return true;
}

int32 FFarmAccounts::Repay(int32 InAmount)
{
	auto Money = Wallet.Gold;
	const int32 Paid = Loan::Repay(Debt, Money, InAmount);
	Wallet.Gold = Money;
	return Paid;
}

FAccountsNight FFarmAccounts::RunNight(int32 InDay, int32 InPayout)
{
	FAccountsNight Night;
	const int32 Before = Milestones::GetReached(Ledger.TotalBetween(1, InDay));

	if (InPayout > 0)
	{
		Wallet.Earn(InPayout);
		Ledger.Add(InDay, InPayout);
	}

	if (Debt == 0)
	{
		Night.Interest = Savings::DailyInterest(Savings);
		Savings = FMath::Min(Savings + Night.Interest, FWallet::GoldCap);
	}

	Night.NewMilestones = Milestones::GetReached(Ledger.TotalBetween(1, InDay)) - Before;
	return Night;
}

int32 FFarmAccounts::PayTax(int32 InDay)
{
	const auto Tax = IncomeTax::TaxFor(Ledger.TotalBetween(InDay - TaxWindowDays + 1, InDay));
	if (Tax <= 0) return 0;

	const auto FromWallet = FMath::Min(Tax, FMath::Max(0, Wallet.Gold - TaxFloorGold));
	if (FromWallet > 0) Wallet.Spend(FromWallet);

	const auto FromSavings = FMath::Min(Tax - FromWallet, Savings);
	Savings -= FromSavings;

	// Whatever is left of the tax is forgiven; it never becomes debt.
	return FromWallet + FromSavings;
}

int32 FFarmAccounts::GetSeasonIncome(int32 InDay) const
{
	return Ledger.TotalBetween(InDay - FarmCalendar::GetDayOfSeason(InDay) + 1, InDay);
}

int32 FFarmAccounts::GetTaxSoFar(int32 InDay, int32 InExtra) const
{
	return IncomeTax::TaxFor(GetSeasonIncome(InDay) + InExtra);
}
