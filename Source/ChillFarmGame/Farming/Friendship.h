#pragma once

#include "CoreMinimal.h"

// One villager's friendship with the player. Plain state, owned by whatever holds it later
// (the game does not use it yet).
struct FFriendState
{
	int32 Points = 0;
	int32 LastTalkDay = 0;
	int32 LastGiftDay = 0;
};

namespace Friendship
{
	// Points a talk or a gift is worth. One of each counts per day.
	inline constexpr int32 TalkPoints = 2;
	inline constexpr int32 LikedGiftPoints = 20;
	inline constexpr int32 PlainGiftPoints = 8;

	// A heart is this many points; the most a villager can have is MaxHearts hearts.
	inline constexpr int32 PointsPerHeart = 50;
	inline constexpr int32 MaxHearts = 10;

	// Whether a talk on this day counts: false when the villager was already talked to today.
	CHILLFARMGAME_API bool Talk(FFriendState& InOutState, int32 InDay);

	// Whether a gift on this day counts: false when a gift was already given today.
	CHILLFARMGAME_API bool Gift(FFriendState& InOutState, int32 InDay, bool bInLiked);

	// Whole hearts for a point total, clamped to 0..MaxHearts.
	CHILLFARMGAME_API int32 GetHearts(int32 InPoints);
}
