#include "Loan.h"

namespace Loan
{
	bool Borrow(int32& InOutDebt, int32& InOutMoney, int32 InAmount)
	{
		if (InOutDebt != 0 || InAmount < 1 || InAmount > MaxAmount) return false;

		// Rounding up: (Amount * InterestPercent + 99) / 100 for whole per cent of 100.
		const int32 Interest = (InAmount * InterestPercent + 99) / 100;
		InOutDebt = InAmount + Interest;
		InOutMoney += InAmount;
		return true;
	}

	int32 Repay(int32& InOutDebt, int32& InOutMoney, int32 InAmount)
	{
		const int32 Paid = FMath::Clamp(InAmount, 0, FMath::Min(InOutDebt, InOutMoney));
		InOutDebt -= Paid;
		InOutMoney -= Paid;
		return Paid;
	}
}
