#include "Gifts.h"

namespace Gifts
{
	namespace
	{
		constexpr int32 LovedPoints = 8;
		constexpr int32 LikedPoints = 4;
		constexpr int32 NeutralPoints = 1;
		constexpr int32 DislikedPoints = -4;
		constexpr int32 BirthdayMultiplier = 3;
	}

	int32 GetPoints(EGiftTaste InTaste, bool bInBirthday)
	{
		int32 Points = 0;
		switch (InTaste)
		{
			case EGiftTaste::Loved: Points = LovedPoints; break;
			case EGiftTaste::Liked: Points = LikedPoints; break;
			case EGiftTaste::Neutral: Points = NeutralPoints; break;
			case EGiftTaste::Disliked: Points = DislikedPoints; break;
		}
		return bInBirthday ? Points * BirthdayMultiplier : Points;
	}
}
