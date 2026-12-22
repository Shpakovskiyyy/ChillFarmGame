#include "FarmBooks.h"

#include "IncomeTax.h"
#include "Insurance.h"
#include "Loan.h"
#include "Savings.h"

bool FFarmBooks::Deposit(int32 InAmount, FWallet& InOutWallet)
{
	if (InAmount <= 0 || BankBalance > MAX_int32 - InAmount) return false;
	if (!InOutWallet.Spend(InAmount)) return false;
	BankBalance += InAmount;
	return true;
}

bool FFarmBooks::Withdraw(int32 InAmount, FWallet& InOutWallet)
{
	if (InAmount <= 0 || BankBalance < InAmount) return false;
	if (InOutWallet.Gold > FWallet::GoldCap - InAmount) return false;
	BankBalance -= InAmount;
	InOutWallet.Earn(InAmount);
	return true;
}

void FFarmBooks::EndDay(int32 InDay, int32 InEarned)
{
	// The ledger itself ignores days below 1 and amounts of 0 or less.
	Earnings.Add(InDay, InEarned);

	// Only credit a whole day's interest when it fits. The ledger and tax calendar still advance.
	const int32 Interest = Savings::DailyInterest(BankBalance);
	if (BankBalance <= MAX_int32 - Interest) BankBalance += Interest;

	// The tax falls on the last day of each period; days below 1 are never taxed.
	const auto bPeriodEnd = InDay >= 1 && InDay % FarmBooksRules::TaxPeriodDays == 0;
	if (bPeriodEnd)
	{
		const int32 PeriodIncome = Earnings.TotalBetween(InDay - FarmBooksRules::TaxPeriodDays + 1, InDay);
		TaxOwed += IncomeTax::TaxFor(PeriodIncome);
	}
}

bool FFarmBooks::Borrow(int32 InAmount, FWallet& InOutWallet)
{
	if (InAmount <= 0 || InOutWallet.Gold > FWallet::GoldCap - InAmount) return false;
	return Loan::Borrow(LoanDebt, InOutWallet.Gold, InAmount);
}

int32 FFarmBooks::Repay(int32 InAmount, FWallet& InOutWallet)
{
	return Loan::Repay(LoanDebt, InOutWallet.Gold, InAmount);
}

int32 FFarmBooks::PayTax(FWallet& InOutWallet)
{
	const int32 Paid = FMath::Min(TaxOwed, InOutWallet.Gold);
	if (Paid > 0 && InOutWallet.Spend(Paid))
	{
		TaxOwed -= Paid;
		return Paid;
	}
	return 0;
}

int32 FFarmBooks::ClaimStorm(int32 InLoss, bool bInInsured, FWallet& InOutWallet)
{
	const int32 Before = InOutWallet.Gold;
	InOutWallet.Earn(Insurance::Payout(InLoss, bInInsured));
	return InOutWallet.Gold - Before;
}

void FFarmBooks::Capture(FFarmBooksSave& OutSave) const
{
	OutSave.BankBalance = BankBalance;
	OutSave.LoanDebt = LoanDebt;
	OutSave.TaxOwed = TaxOwed;
	OutSave.Earnings = Earnings.Totals;
}

void FFarmBooks::Apply(const FFarmBooksSave& InSave)
{
	BankBalance = InSave.BankBalance;
	LoanDebt = InSave.LoanDebt;
	TaxOwed = InSave.TaxOwed;
	Earnings.Totals = InSave.Earnings;
}
