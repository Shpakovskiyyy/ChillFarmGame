#include "PreserveJar.h"

namespace PreserveJar
{
	bool Fill(FPreserveJar& InOutJar, int32 InBasePrice)
	{
		if (InOutJar.bFull || InBasePrice <= 0) return false;
		InOutJar.bFull = true;
		InOutJar.BasePrice = InBasePrice;
		InOutJar.NightsLeft = Nights;
		return true;
	}

	void PassNight(FPreserveJar& InOutJar)
	{
		if (!InOutJar.bFull) return;
		InOutJar.NightsLeft = FMath::Max(0, InOutJar.NightsLeft - 1);
	}

	bool IsReady(const FPreserveJar& InJar)
	{
		return InJar.bFull && InJar.NightsLeft == 0;
	}

	int32 TakeOut(FPreserveJar& InOutJar)
	{
		if (!IsReady(InOutJar)) return 0;
		const int32 Price = InOutJar.BasePrice * 2 + Bonus;
		InOutJar = FPreserveJar{};
		return Price;
	}
}
