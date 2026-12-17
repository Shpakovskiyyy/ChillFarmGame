#include "Well.h"

void FWell::PassHours(int32 InHours)
{
	if (InHours <= 0) return;

	Water = FMath::Min(Water + InHours, WellCapacity);
}

int32 FWell::Draw(int32 InAmount)
{
	if (InAmount <= 0) return 0;

	const int32 Taken = FMath::Min(InAmount, Water);
	Water -= Taken;
	return Taken;
}
