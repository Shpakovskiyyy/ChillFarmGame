#include "Bundle.h"

int32 FBundle::Missing(int32 InItem) const
{
	const int32* RequiredCount = Required.Find(InItem);
	const int32* GivenCount = Given.Find(InItem);
	const int32 Need = RequiredCount ? *RequiredCount : 0;
	const int32 Have = GivenCount ? *GivenCount : 0;
	return FMath::Max(0, Need - Have);
}

int32 FBundle::Deposit(int32 InItem, int32 InCount)
{
	if (InCount <= 0) return 0;
	if (!Required.Contains(InItem)) return 0;

	const int32 Accepted = FMath::Min(InCount, Missing(InItem));
	if (Accepted <= 0) return 0;

	Given.FindOrAdd(InItem) += Accepted;
	return Accepted;
}

bool FBundle::IsComplete() const
{
	for (const auto& Pair : Required)
		if (Missing(Pair.Key) > 0) return false;
	return true;
}
