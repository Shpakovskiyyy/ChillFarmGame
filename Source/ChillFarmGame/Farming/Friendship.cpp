#include "Friendship.h"

namespace Friendship
{
	bool Talk(FFriendState& InOutState, int32 InDay)
	{
		if (InDay == InOutState.LastTalkDay) return false;

		InOutState.Points = FMath::Min(InOutState.Points + TalkPoints, PointsPerHeart * MaxHearts);
		InOutState.LastTalkDay = InDay;
		return true;
	}

	bool Gift(FFriendState& InOutState, int32 InDay, bool bInLiked)
	{
		if (InDay == InOutState.LastGiftDay) return false;

		const auto Added = bInLiked ? LikedGiftPoints : PlainGiftPoints;
		InOutState.Points = FMath::Min(InOutState.Points + Added, PointsPerHeart * MaxHearts);
		InOutState.LastGiftDay = InDay;
		return true;
	}

	int32 GetHearts(int32 InPoints)
	{
		return FMath::Clamp(InPoints / PointsPerHeart, 0, MaxHearts);
	}
}
