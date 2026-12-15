#pragma once

#include "CoreMinimal.h"

// A farm loan: borrow against a debt, then pay it back. Pure rules over plain numbers; the
// game does not use them yet.
namespace Loan
{
	// The most that can be borrowed at once, and only with no debt.
	inline constexpr int32 MaxAmount = 5000;

	// The interest added to a loan, per cent, rounded up.
	inline constexpr int32 InterestPercent = 10;

	// Takes the loan if there is no debt and the amount is 1..MaxAmount. Money goes up by the
	// amount and the debt becomes the amount plus the interest, rounded up. Returns whether
	// the loan went through; nothing changes when it does not.
	CHILLFARMGAME_API bool Borrow(int32& InOutDebt, int32& InOutMoney, int32 InAmount);

	// Pays back the smallest of the amount, the debt and the money, and returns what was paid.
	// A negative amount pays 0.
	CHILLFARMGAME_API int32 Repay(int32& InOutDebt, int32& InOutMoney, int32 InAmount);
}
