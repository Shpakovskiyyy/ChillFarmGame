#pragma once

#include "CoreMinimal.h"

// The farmer's gold. A pure rule: it holds one number and changes it only through Earn and Spend.
struct CHILLFARMGAME_API FWallet
{
	// The most gold a wallet can hold. Earning beyond it fills to the cap and drops the excess.
	static constexpr int32 GoldCap = 999999999;

	int32 Gold = 0;

	// Adds an amount of gold. An amount of 0 or less changes nothing. The total never goes past GoldCap.
	void Earn(int32 InAmount);

	// Takes an amount of gold out. Fails (returns false, nothing changes) for an amount of 0 or
	// less or more than the gold held. Returns true when the gold went down by exactly InAmount.
	bool Spend(int32 InAmount);
};
