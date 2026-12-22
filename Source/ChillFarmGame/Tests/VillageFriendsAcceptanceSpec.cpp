// Acceptance for the village friendships: one It per example that must hold, with exactly the
// numbers from the task. No world needed: FVillageFriends is plain state.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "VillageFriends.h"

using namespace TileTestUtils;

namespace VillageFriendsAcceptanceSpecPrivate
{
	// The examples name these villagers: 0 is talked to, 1 gets gifts, 2, 3 and 4 hold saved points.
	const int32 TalkVillager = 0;
	const int32 GiftVillager = 1;
	const int32 SavedLowIndex = 2;
	const int32 SavedTieIndex = 3;
	const int32 SavedLowThird = 4;  // the example's third villager, with the fewer points

	// Every villager: six entries, indices 0..5.
	const int32 SixVillagerStates = 6;

	const int32 TalkPointsOne = 2;
	const int32 TalkPointsTwo = 4;

	// Villager 1's birthday is day of year 38; day 150 is 38 + 112, the next year.
	const int32 BirthdayDayFirst = 38;
	const int32 BirthdayDayNext = 150;
	const int32 BirthdayLikedPoints = 12;

	// The drift example: contact on day 1; 13 days later is no drift, 14 is a drop of 2.
	const int32 ContactDay = 1;
	const int32 NightNoDriftDay = 14;
	const int32 NightDriftDay = 15;
	const int32 DriftStartPoints = 60;
	const int32 DriftAfterPoints = 58;

	// The floor example: 51 points is 1 heart, last contact day 1, Night on day 30.
	const int32 FloorStartPoints = 51;
	const int32 FloorAfterPoints = 50;
	const int32 FloorNightDay = 30;

	// The totals example: indices 2, 3, 4 with 100, 100 and 30 points.
	const int32 TotalSavedPoints = 100;
	const int32 TotalLowPoints = 30;
	const int32 TotalHeartsExpected = 4;

	FFriendState AcceptanceFriendState(int32 InPoints, int32 InLastContactDay)
	{
		FFriendState State;
		State.Points = InPoints;
		State.LastTalkDay = InLastContactDay;
		State.LastGiftDay = InLastContactDay;
		return State;
	}

	TArray<FFriendState> SixStates()
	{
		TArray<FFriendState> States;
		States.SetNum(SixVillagerStates);  // six default (0-point) states
		return States;
	}
}

BEGIN_DEFINE_SPEC(FVillageFriendsAcceptanceSpec, "ChillFarmGame.Farming.VillageFriends.Acceptance", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FVillageFriendsAcceptanceSpec)

void FVillageFriendsAcceptanceSpec::Define()
{
	using namespace VillageFriendsAcceptanceSpecPrivate;

	Describe("The examples that must hold", [this]()
	{
		It("talks once a day: 2 points the first talk, not applied again, 4 the next day", [this]()
		{
			auto Friends = FVillageFriends();

			const auto First = Friends.Talk(TalkVillager, 3);
			TestTrue(TEXT("Applied"), First.bApplied);
			TestEq(*this, TEXT("HeartsBefore"), First.HeartsBefore, 0);
			TestEq(*this, TEXT("HeartsAfter"), First.HeartsAfter, 0);
			TestEq(*this, TEXT("Points after the first talk"), Friends.GetState(TalkVillager).Points, TalkPointsOne);

			const auto Again = Friends.Talk(TalkVillager, 3);
			TestFalse(TEXT("Applied"), Again.bApplied);
			TestEq(*this, TEXT("Points unchanged"), Friends.GetState(TalkVillager).Points, TalkPointsOne);

			const auto NextDay = Friends.Talk(TalkVillager, 4);
			TestTrue(TEXT("Applied"), NextDay.bApplied);
			TestEq(*this, TEXT("Points after the second day"), Friends.GetState(TalkVillager).Points, TalkPointsTwo);
		});

		It("gifts once a day: a Loved gift is 8 points, a second gift that day changes nothing", [this]()
		{
			auto Friends = FVillageFriends();

			const auto First = Friends.Gift(GiftVillager, EGiftTaste::Loved, 10);
			TestTrue(TEXT("Applied"), First.bApplied);
			TestEq(*this, TEXT("Points after the gift"), Friends.GetState(GiftVillager).Points, 8);

			const auto Again = Friends.Gift(GiftVillager, EGiftTaste::Loved, 10);
			TestFalse(TEXT("Applied"), Again.bApplied);
			TestEq(*this, TEXT("Points unchanged"), Friends.GetState(GiftVillager).Points, 8);
			TestEq(*this, TEXT("Last gift day unchanged"), Friends.GetState(GiftVillager).LastGiftDay, 10);
		});

		It("triples a gift on the villager's birthday: a Liked gift is 12 points on days 38 and 150", [this]()
		{
			auto Friends = FVillageFriends();

			const auto First = Friends.Gift(GiftVillager, EGiftTaste::Liked, BirthdayDayFirst);
			TestTrue(TEXT("Applied"), First.bApplied);
			TestEq(*this, TEXT("Points on the birthday"), Friends.GetState(GiftVillager).Points, BirthdayLikedPoints);

			const auto NextYear = Friends.Gift(GiftVillager, EGiftTaste::Liked, BirthdayDayNext);
			TestTrue(TEXT("Applied"), NextYear.bApplied);
			TestEq(*this, TEXT("Points on the next year's birthday"), Friends.GetState(GiftVillager).Points, 2 * BirthdayLikedPoints);
		});

		It("leaves a Disliked gift at 0 points", [this]()
		{
			auto Friends = FVillageFriends();

			const auto Event = Friends.Gift(TalkVillager, EGiftTaste::Disliked, 5);
			TestTrue(TEXT("Applied"), Event.bApplied);
			TestEq(*this, TEXT("Points stay 0"), Friends.GetState(TalkVillager).Points, 0);
		});

		It("caps a talk at 50 points: 48 becomes 50 with 0 then 1 heart", [this]()
		{
			auto Friends = FVillageFriends();
			auto States = SixStates();
			States[TalkVillager] = AcceptanceFriendState(48, 0);
			Friends.SetStates(States);

			const auto Event = Friends.Talk(TalkVillager, 3);
			TestTrue(TEXT("Applied"), Event.bApplied);
			TestEq(*this, TEXT("HeartsBefore"), Event.HeartsBefore, 0);
			TestEq(*this, TEXT("HeartsAfter"), Event.HeartsAfter, 1);
			TestEq(*this, TEXT("Points capped at one heart"), Friends.GetState(TalkVillager).Points, 50);
		});

		It("caps a Loved gift at 500 points: 499 becomes 500 with 10 hearts", [this]()
		{
			auto Friends = FVillageFriends();
			auto States = SixStates();
			States[TalkVillager] = AcceptanceFriendState(499, 0);
			Friends.SetStates(States);

			const auto Event = Friends.Gift(TalkVillager, EGiftTaste::Loved, 3);
			TestTrue(TEXT("Applied"), Event.bApplied);
			TestEq(*this, TEXT("HeartsAfter"), Event.HeartsAfter, 10);
			TestEq(*this, TEXT("Points capped at 500"), Friends.GetState(TalkVillager).Points, 500);
		});

		It("drifts an ignored villager: no drop after 13 days, 2 points after 14", [this]()
		{
			auto Friends = FVillageFriends();
			auto States = SixStates();
			States[TalkVillager] = AcceptanceFriendState(DriftStartPoints, ContactDay);
			Friends.SetStates(States);

			Friends.Night(NightNoDriftDay);  // 13 days after the contact
			TestEq(*this, TEXT("Points after 13 days"), Friends.GetState(TalkVillager).Points, DriftStartPoints);

			Friends.Night(NightDriftDay);    // 14 days after the contact
			TestEq(*this, TEXT("Points after 14 days"), Friends.GetState(TalkVillager).Points, DriftAfterPoints);
		});

		It("never drifts below the current heart: 51 points drops to 50, not 49", [this]()
		{
			auto Friends = FVillageFriends();
			auto States = SixStates();
			States[TalkVillager] = AcceptanceFriendState(FloorStartPoints, ContactDay);
			Friends.SetStates(States);

			Friends.Night(FloorNightDay);
			TestEq(*this, TEXT("Points at the floor"), Friends.GetState(TalkVillager).Points, FloorAfterPoints);
		});

		It("totals the hearts and picks the favourite: 100, 100, 30 gives 4 hearts and index 2", [this]()
		{
			auto Friends = FVillageFriends();
			auto States = SixStates();
			States[SavedLowIndex] = AcceptanceFriendState(TotalSavedPoints, 0);
			States[SavedTieIndex] = AcceptanceFriendState(TotalSavedPoints, 0);
			States[SavedLowThird] = AcceptanceFriendState(TotalLowPoints, 0);
			Friends.SetStates(States);

			TestEq(*this, TEXT("Total hearts"), Friends.TotalHearts(), TotalHeartsExpected);
			TestEq(*this, TEXT("Favourite"), Friends.Favourite(), SavedLowIndex);
		});

		It("starts empty: favourite -1 and 0 total hearts", [this]()
		{
			auto Friends = FVillageFriends();
			TestEq(*this, TEXT("Favourite"), Friends.Favourite(), -1);
			TestEq(*this, TEXT("Total hearts"), Friends.TotalHearts(), 0);
		});

		It("saves and loads: a new object holds the same points and last-contact days", [this]()
		{
			auto Played = FVillageFriends();
			// SetStates replaces all six states, so it runs before the live Talk and Gift.
			auto States = SixStates();
			States[SavedLowIndex] = AcceptanceFriendState(TotalSavedPoints, 5);
			Played.SetStates(States);
			Played.Talk(TalkVillager, 3);
			Played.Gift(GiftVillager, EGiftTaste::Loved, 10);

			auto Saved = FVillageFriendsSave();
			Saved.Save(Played);

			auto Fresh = FVillageFriends();
			Saved.Load(Fresh);

			TestEq(*this, TEXT("Talk points"), Fresh.GetState(TalkVillager).Points, Played.GetState(TalkVillager).Points);
			TestEq(*this, TEXT("Talk day"), Fresh.GetState(TalkVillager).LastTalkDay, 3);
			TestEq(*this, TEXT("Gift points"), Fresh.GetState(GiftVillager).Points, Played.GetState(GiftVillager).Points);
			TestEq(*this, TEXT("Gift day"), Fresh.GetState(GiftVillager).LastGiftDay, 10);
			TestEq(*this, TEXT("Saved points"), Fresh.GetState(SavedLowIndex).Points, TotalSavedPoints);
			TestEq(*this, TEXT("Saved contact day"), Fresh.GetState(SavedLowIndex).LastTalkDay, 5);
			TestEq(*this, TEXT("Untouched villager"), Fresh.GetState(SavedTieIndex).Points, 0);
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
