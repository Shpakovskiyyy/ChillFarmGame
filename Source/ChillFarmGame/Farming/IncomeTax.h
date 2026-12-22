#pragma once

#include "CoreMinimal.h"

// What income tax takes from a sum of money. Each rate applies only to its own slice of the income:
// the first FreeSlice is free, MidSlice up to HighSlice is taxed the middle rate, the rest the high
// rate. FFarmAccounts takes it at the end of a season.
namespace IncomeTax
{
	// Income up to this pays nothing.
	inline constexpr int32 FreeSlice = 1000;

	// Income above FreeSlice up to this is taxed the middle rate.
	inline constexpr int32 HighSlice = 5000;

	// Percent applied to the slice from FreeSlice to HighSlice.
	inline constexpr int32 MidRatePercent = 10;

	// Percent applied to everything above HighSlice.
	inline constexpr int32 HighRatePercent = 20;

	// The tax on an income, each slice rounded down on its own. An income of 0 or less pays 0.
	CHILLFARMGAME_API int32 TaxFor(int32 InIncome);
}
