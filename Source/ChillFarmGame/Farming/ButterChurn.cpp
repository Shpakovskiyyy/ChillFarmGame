#include "ButterChurn.h"

namespace ButterChurn
{
	int32 Butter(int32 InLitres)
	{
		return FMath::Max(InLitres, 0) / LitresPerButter;
	}

	int32 Leftover(int32 InLitres)
	{
		return FMath::Max(InLitres, 0) % LitresPerButter;
	}

	int32 Seconds(int32 InLitres)
	{
		return Butter(InLitres) * SecondsPerButter;
	}
}
