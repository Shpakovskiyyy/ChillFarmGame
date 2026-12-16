#include "Wallet.h"

void FWallet::Earn(int32 InAmount)
{
	if (InAmount <= 0) return;

	// Sum in 64 bits so two big earnings cannot overflow before the clamp.
	const int64 Total = static_cast<int64>(Gold) + static_cast<int64>(InAmount);
	Gold = static_cast<int32>(FMath::Min<int64>(Total, static_cast<int64>(GoldCap)));
}

bool FWallet::Spend(int32 InAmount)
{
	if (InAmount <= 0 || InAmount > Gold) return false;

	Gold -= InAmount;
	return true;
}
