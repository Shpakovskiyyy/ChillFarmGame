#include "FeedStore.h"

namespace FeedStore
{
	int32 Feed(int32& InOutStore, int32 InAnimals)
	{
		const auto Animals = FMath::Max(InAnimals, 0);
		const auto Fed = FMath::Min(FMath::Max(InOutStore, 0), Animals);
		InOutStore -= Fed;
		return Fed;
	}

	int32 GetDaysLeft(int32 InStore, int32 InAnimals)
	{
		if (InAnimals <= 0) return 0;
		return FMath::Max(InStore, 0) / InAnimals;
	}
}
