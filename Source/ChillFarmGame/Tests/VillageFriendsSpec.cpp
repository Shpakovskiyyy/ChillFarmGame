// The village friendship rules one by one: the once-a-day checks, the clamps, the drift and its
// floor, the favourite, and the save round trip. Plain state, no world.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "VillageFriends.h"
#include "VillageSchedule.h"

using namespace TileTestUtils;

namespace VFSpecPrivate
{
	inline constexpr int32 VFSpecVillagerCount = VillageSchedule::TownsfolkCount;
	inline constexpr int32 VFSpecOutOfRange = VillageSchedule::TownsfolkCount;
	inline constexpr int32 VFSpecNegative = -1;

	inline constexpr int32 VFSpecTalkDay = 5;
	inline constexpr int32 VFSpecTalkAgainDay = 6;

	// Villager 1's birthday is day 38 of the year.
	inline constexpr int32 VFSpecBirthdayDay = 38;

	// The drift example numbers: contact on day 1, a drop of 2 per night from day 15. The start
	// points are 60 (1 heart), so the floor of 50 does not hide the drop.
	inline constexpr int32 VFSpecContactDay = 1;
	inline constexpr int32 VFSpecDriftNightDay = 15;
	inline constexpr int32 VFSpecLateNightDay = 30;
	inline constexpr int32 VFSpecDriftStartPoints = 60;
	inline constexpr int32 VFSpecDriftAfterOneNight = 58;
	inline constexpr int32 VFSpecDriftAfterTwoNights = 56;
	inline constexpr int32 VFSpecFullPoints = 500;

	// The heart total example: 49, 50, 499 and 500 points are 0, 1, 9 and 10 hearts.
	inline constexpr int32 VFSpecBelowHeartPoints = 49;
	inline constexpr int32 VFSpecOneHeartPoints = 50;
	inline constexpr int32 VFSpecAlmostFullPoints = 499;
	inline constexpr int32 VFSpecTotalHeartsExpected = 20;

	// 48 points is two talk points below one heart; a Disliked taste takes 12 off a full 500.
	inline constexpr int32 VFSpecTwoBelowOneHeart = 48;
	inline constexpr int32 VFSpecFullAfterDislike = 488;

	FFriendState StateWith(int32 InPoints, int32 InContactDay)
	{
		FFriendState State;
		State.Points = InPoints;
		State.LastTalkDay = InContactDay;
		State.LastGiftDay = InContactDay;
		return State;
	}

	TArray<FFriendState> ZeroStates()
	{
		TArray<FFriendState> States;
		States.SetNumZeroed(VFSpecVillagerCount);
		return States;
	}
}

BEGIN_DEFINE_SPEC(FVillageFriendsSpec, "ChillFarmGame.Farming.VillageFriends", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FVillageFriendsSpec)

void FVillageFriendsSpec::Define()
{
	using namespace VFSpecPrivate;

	Describe("The friendship rules", [this]()
	{
		It("applies nothing for an out-of-range villager", [this]()
		{
			auto Friends = FVillageFriends();

			TestFalse(TEXT("Talk above the range"), Friends.Talk(VFSpecOutOfRange, VFSpecTalkDay).bApplied);
			TestFalse(TEXT("Talk below the range"), Friends.Talk(VFSpecNegative, VFSpecTalkDay).bApplied);
			TestFalse(TEXT("Gift above the range"), Friends.Gift(VFSpecOutOfRange, EGiftTaste::Loved, VFSpecTalkDay).bApplied);
			TestFalse(TEXT("Gift below the range"), Friends.Gift(VFSpecNegative, EGiftTaste::Loved, VFSpecTalkDay).bApplied);
			TestEq(*this, TEXT("Total hearts stay 0"), Friends.TotalHearts(), 0);
			TestEq(*this, TEXT("Favourite stays -1"), Friends.Favourite(), -1);
		});

		It("gives each villager its own once-a-day talk and gift", [this]()
		{
			auto Friends = FVillageFriends();

			TestTrue(TEXT("Talk to the first"), Friends.Talk(0, VFSpecTalkDay).bApplied);
			TestTrue(TEXT("Talk to the second the same day"), Friends.Talk(1, VFSpecTalkDay).bApplied);
			TestFalse(TEXT("Talk to the first again the same day"), Friends.Talk(0, VFSpecTalkDay).bApplied);
			TestTrue(TEXT("Talk to the first the next day"), Friends.Talk(0, VFSpecTalkAgainDay).bApplied);
			TestEq(*this, TEXT("Points of the first"), Friends.GetState(0).Points, 4);
			TestEq(*this, TEXT("Points of the second"), Friends.GetState(1).Points, 2);

			TestTrue(TEXT("Gift to the first"), Friends.Gift(0, EGiftTaste::Neutral, VFSpecTalkDay).bApplied);
			TestTrue(TEXT("Gift to the second the same day"), Friends.Gift(1, EGiftTaste::Neutral, VFSpecTalkDay).bApplied);
			TestFalse(TEXT("Gift to the first again the same day"), Friends.Gift(0, EGiftTaste::Neutral, VFSpecTalkDay).bApplied);
			TestEq(*this, TEXT("Points of the first"), Friends.GetState(0).Points, 5);
			TestEq(*this, TEXT("Points of the second"), Friends.GetState(1).Points, 3);
		});

		It("clamps points to 0..500", [this]()
		{
			auto Friends = FVillageFriends();
			auto States = ZeroStates();
			States[0] = StateWith(VFSpecTwoBelowOneHeart, 0);
			States[1] = StateWith(VFSpecFullPoints, 0);
			Friends.SetStates(States);

			const auto Talked = Friends.Talk(0, VFSpecTalkDay);
			TestTrue(TEXT("Talk applied"), Talked.bApplied);
			TestEq(*this, TEXT("HeartsBefore"), Talked.HeartsBefore, 0);
			TestEq(*this, TEXT("HeartsAfter"), Talked.HeartsAfter, 1);
			TestEq(*this, TEXT("Points at one heart"), Friends.GetState(0).Points, VFSpecOneHeartPoints);

			const auto FullTalk = Friends.Talk(1, VFSpecTalkDay);
			TestTrue(TEXT("Full talk still applies"), FullTalk.bApplied);
			TestEq(*this, TEXT("HeartsAfter"), FullTalk.HeartsAfter, 10);
			TestEq(*this, TEXT("Points stay full"), Friends.GetState(1).Points, VFSpecFullPoints);

			// A Disliked taste subtracts, but the points never go below 0.
			const auto Disliked = Friends.Gift(2, EGiftTaste::Disliked, VFSpecTalkDay);
			TestTrue(TEXT("Disliked gift applies"), Disliked.bApplied);
			TestEq(*this, TEXT("Points stay 0"), Friends.GetState(2).Points, 0);

			// On a birthday the dislike is tripled; it still only takes points away down to the clamp.
			const auto BirthdayDisliked = Friends.Gift(1, EGiftTaste::Disliked, VFSpecBirthdayDay);
			TestTrue(TEXT("Birthday dislike applies"), BirthdayDisliked.bApplied);
			TestEq(*this, TEXT("Points after the tripled dislike"), Friends.GetState(1).Points, VFSpecFullAfterDislike);
		});

		It("does not drift a villager that was never contacted", [this]()
		{
			auto Friends = FVillageFriends();
			auto States = ZeroStates();
			States[0] = StateWith(VFSpecDriftStartPoints, 0);
			Friends.SetStates(States);

			Friends.Night(VFSpecLateNightDay);
			TestEq(*this, TEXT("Points unchanged"), Friends.GetState(0).Points, VFSpecDriftStartPoints);
		});

		It("drifts an ignored villager down to its current heart, never below", [this]()
		{
			auto Friends = FVillageFriends();
			auto States = ZeroStates();
			States[0] = StateWith(VFSpecDriftStartPoints, VFSpecContactDay);
			States[1] = StateWith(VFSpecFullPoints, VFSpecContactDay);
			Friends.SetStates(States);

			Friends.Night(VFSpecDriftNightDay);   // 14 days after the contact
			TestEq(*this, TEXT("Points after one night"), Friends.GetState(0).Points, VFSpecDriftAfterOneNight);
			TestEq(*this, TEXT("Full stays full"), Friends.GetState(1).Points, VFSpecFullPoints);

			// Every night call costs the same flat 2 points, until the heart floor.
			Friends.Night(VFSpecLateNightDay);
			TestEq(*this, TEXT("Points after a second night"), Friends.GetState(0).Points, VFSpecDriftAfterTwoNights);
		});

		It("keeps the heart floor: 51 points drop to 50, not 49", [this]()
		{
			auto Friends = FVillageFriends();
			auto States = ZeroStates();
			States[0] = StateWith(VFSpecOneHeartPoints + 1, VFSpecContactDay);
			Friends.SetStates(States);

			Friends.Night(VFSpecLateNightDay);
			TestEq(*this, TEXT("Points at the floor"), Friends.GetState(0).Points, VFSpecOneHeartPoints);
			TestEq(*this, TEXT("Total hearts still one"), Friends.TotalHearts(), 1);
		});

		It("totals the hearts across the six villagers", [this]()
		{
			auto Friends = FVillageFriends();
			auto States = ZeroStates();
			States[0] = StateWith(VFSpecBelowHeartPoints, 0);
			States[1] = StateWith(VFSpecOneHeartPoints, 0);
			States[2] = StateWith(VFSpecAlmostFullPoints, 0);
			States[3] = StateWith(VFSpecFullPoints, 0);
			Friends.SetStates(States);

			TestEq(*this, TEXT("Total hearts"), Friends.TotalHearts(), VFSpecTotalHeartsExpected);
		});

		It("picks the favourite, ties to the lower index, and -1 when all are 0", [this]()
		{
			auto Friends = FVillageFriends();
			TestEq(*this, TEXT("Empty favourite"), Friends.Favourite(), -1);

			auto States = ZeroStates();
			States[4] = StateWith(30, 0);
			Friends.SetStates(States);
			TestEq(*this, TEXT("Only friend"), Friends.Favourite(), 4);

			// A tie goes to the lower index.
			States[1] = StateWith(30, 0);
			Friends.SetStates(States);
			TestEq(*this, TEXT("Tie favourite"), Friends.Favourite(), 1);

			// A clear winner wins however high its index.
			States[5] = StateWith(31, 0);
			Friends.SetStates(States);
			TestEq(*this, TEXT("Clear favourite"), Friends.Favourite(), 5);
		});

		It("pads a short SetStates and ignores extra entries", [this]()
		{
			auto Friends = FVillageFriends();
			TArray<FFriendState> Short;
			Short.Add(StateWith(50, 0));
			Friends.SetStates(Short);
			TestEq(*this, TEXT("First villager"), Friends.GetState(0).Points, VFSpecOneHeartPoints);
			TestEq(*this, TEXT("Missing villager defaults"), Friends.GetState(VFSpecVillagerCount - 1).Points, 0);
			TestEq(*this, TEXT("Total hearts of the short set"), Friends.TotalHearts(), 1);

			TArray<FFriendState> Long = ZeroStates();
			Long[0] = StateWith(VFSpecFullPoints, 0);
			Long.Add(StateWith(VFSpecFullPoints, 0));
			Long.Add(StateWith(VFSpecFullPoints, 0));
			Friends.SetStates(Long);
			TestEq(*this, TEXT("Extra entries are ignored"), Friends.TotalHearts(), 10);
		});

		It("saves and loads: a new object holds the same state, and an empty save resets", [this]()
		{
			auto Played = FVillageFriends();
			auto States = ZeroStates();
			States[2] = StateWith(VFSpecDriftStartPoints, 5);
			Played.SetStates(States);
			Played.Talk(0, VFSpecTalkDay);
			Played.Gift(1, EGiftTaste::Loved, VFSpecTalkDay);

			auto Saved = FVillageFriendsSave();
			Saved.Save(Played);

			auto Fresh = FVillageFriends();
			Saved.Load(Fresh);
			TestEq(*this, TEXT("Talk points"), Fresh.GetState(0).Points, Played.GetState(0).Points);
			TestEq(*this, TEXT("Talk day"), Fresh.GetState(0).LastTalkDay, VFSpecTalkDay);
			TestEq(*this, TEXT("Gift points"), Fresh.GetState(1).Points, Played.GetState(1).Points);
			TestEq(*this, TEXT("Gift day"), Fresh.GetState(1).LastGiftDay, VFSpecTalkDay);
			TestEq(*this, TEXT("Saved points"), Fresh.GetState(2).Points, VFSpecDriftStartPoints);
			TestEq(*this, TEXT("Saved contact day"), Fresh.GetState(2).LastTalkDay, 5);
			TestEq(*this, TEXT("Untouched villager"), Fresh.GetState(3).Points, 0);
			TestEq(*this, TEXT("Total hearts match"), Fresh.TotalHearts(), Played.TotalHearts());
			TestEq(*this, TEXT("Favourite matches"), Fresh.Favourite(), Played.Favourite());

			// A loaded save replaces the target's states, it does not merge into them.
			auto EmptySave = FVillageFriendsSave();
			EmptySave.Load(Fresh);
			TestEq(*this, TEXT("Empty save resets the points"), Fresh.GetState(0).Points, 0);
			TestEq(*this, TEXT("Empty save resets the day"), Fresh.GetState(0).LastTalkDay, 0);
			TestEq(*this, TEXT("Empty save resets the total"), Fresh.TotalHearts(), 0);
			TestEq(*this, TEXT("Empty save resets the favourite"), Fresh.Favourite(), -1);
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
