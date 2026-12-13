// Friendship points with shopkeepers.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Friendship.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FFriendshipSpec, "ChillFarmGame.Farming.Friendship", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FFriendshipSpec)

void FFriendshipSpec::Define()
{
	Describe("Talk", [this]()
	{
		It("counts once per day", [this]()
		{
			FFriendState State;

			TestTrue(TEXT("Talk day 1"), Friendship::Talk(State, 1));
			TestEq(*this, TEXT("Points after talk day 1"), State.Points, Friendship::TalkPoints);
			TestEq(*this, TEXT("LastTalkDay"), State.LastTalkDay, 1);

			TestFalse(TEXT("Repeat talk day 1"), Friendship::Talk(State, 1));
			TestEq(*this, TEXT("Points after repeat"), State.Points, Friendship::TalkPoints);

			TestTrue(TEXT("Talk day 2"), Friendship::Talk(State, 2));
			TestEq(*this, TEXT("Points after talk day 2"), State.Points, 2 * Friendship::TalkPoints);
		});
	});

	Describe("Gift", [this]()
	{
		It("counts once per day and adds more than a talk", [this]()
		{
			FFriendState State;

			// Reach day 2 with one talk, as the example does.
			TestTrue(TEXT("Talk day 1"), Friendship::Talk(State, 1));
			TestTrue(TEXT("Talk day 2"), Friendship::Talk(State, 2));
			TestEq(*this, TEXT("Points before gift"), State.Points, 2 * Friendship::TalkPoints);

			TestTrue(TEXT("Liked gift day 2"), Friendship::Gift(State, 2, true));
			TestEq(*this, TEXT("Points after liked gift"), State.Points, 2 * Friendship::TalkPoints + Friendship::LikedGiftPoints);
			TestEq(*this, TEXT("LastGiftDay"), State.LastGiftDay, 2);

			TestFalse(TEXT("Repeat gift day 2"), Friendship::Gift(State, 2, false));
			TestEq(*this, TEXT("Points after repeat"), State.Points, 2 * Friendship::TalkPoints + Friendship::LikedGiftPoints);

			TestTrue(TEXT("Plain gift day 3"), Friendship::Gift(State, 3, false));
			TestEq(*this, TEXT("Points after plain gift"), State.Points, 2 * Friendship::TalkPoints + Friendship::LikedGiftPoints + Friendship::PlainGiftPoints);
		});
	});

	Describe("Cap", [this]()
	{
		It("stops points at the most a villager can hold", [this]()
		{
			const int32 Cap = Friendship::PointsPerHeart * Friendship::MaxHearts;

			FFriendState State;
			State.Points = Cap - 1;
			TestTrue(TEXT("Talk near the cap"), Friendship::Talk(State, 1));
			TestEq(*this, TEXT("Points capped by talk"), State.Points, Cap);
			TestTrue(TEXT("Talk on a later day still counts"), Friendship::Talk(State, 2));
			TestEq(*this, TEXT("Points stay capped"), State.Points, Cap);

			FFriendState GiftState;
			GiftState.Points = Cap - 1;
			TestTrue(TEXT("Liked gift near the cap"), Friendship::Gift(GiftState, 1, true));
			TestEq(*this, TEXT("Points capped by gift"), GiftState.Points, Cap);
		});
	});

	Describe("Hearts", [this]()
	{
		It("turns points into whole hearts, clamped", [this]()
		{
			TestEq(*this, TEXT("49 points"), Friendship::GetHearts(49), 0);
			TestEq(*this, TEXT("50 points"), Friendship::GetHearts(50), 1);
			TestEq(*this, TEXT("500 points"), Friendship::GetHearts(Friendship::PointsPerHeart * Friendship::MaxHearts), Friendship::MaxHearts);
			TestEq(*this, TEXT("900 points"), Friendship::GetHearts(900), Friendship::MaxHearts);
			TestEq(*this, TEXT("negative points"), Friendship::GetHearts(-5), 0);
		});
	});
}

#endif
