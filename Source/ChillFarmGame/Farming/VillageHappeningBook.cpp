#include "VillageHappenings.h"

#include "VillagerTalk.h"

#define LOCTEXT_NAMESPACE "VillageHappeningBook"


// The happenings themselves. How to add one: Docs/VillageHappenings.md.
namespace VillageHappeningBookPrivate
{
	using EMove = EHappeningMove;
	using ELook = EHappeningLook;
	using EWhen = EHappeningWhen;
	using EDo = EHappeningEffect;

	using VillageHappenings::SmallThanks;
	using VillageHappenings::BigThanks;

	// Close enough to hear and to be spoken to.
	constexpr double TalkDistance = 450.0;

	FHappeningExit Go(EWhen InWhen, const TCHAR* InNext, int32 InRole = INDEX_NONE, double InDistance = 0.0, float InSeconds = 0.f)
	{
		return { .When = InWhen, .Role = InRole, .Distance = InDistance, .Seconds = InSeconds, .Next = InNext };
	}

	FHappeningExit End(EWhen InWhen, const TCHAR* InEnding, int32 InRole = INDEX_NONE, double InDistance = 0.0, float InSeconds = 0.f)
	{
		return { .When = InWhen, .Role = InRole, .Distance = InDistance, .Seconds = InSeconds, .Ending = InEnding };
	}

	/* The note on the farmer's back. Nothing the player is told may give it away, here or later: only what they see. */

	// Somebody walks up, says good day, pats the farmer on the back and goes.
	FHappening MakeKickMe()
	{
		FHappening Happening;
		Happening.Id = TEXT("KickMe");
		Happening.RestDays = 21;
		Happening.MostReach = 1500.0;
		Happening.LeastStill = 1.5f;
		Happening.Roles = {
			{ .Likes = { EVillagerTrait::Cheerful, EVillagerTrait::Gossip }, .Dislikes = { EVillagerTrait::Shy }, .bFriend = true, .LeastPoints = 1 },
		};
		Happening.Steps = {
			{ .Id = TEXT("Come"), .Acts = { { .Role = 0, .Move = EMove::ToFarmer } }, .Exits = { Go(EWhen::Arrived, TEXT("Greet")) } },
			{ .Id = TEXT("Greet"), .Acts = { { .Role = 0, .Move = EMove::Stay } }, .Cues = { { 0, TEXT("Greet") } },
				.Exits = { End(EWhen::FarmerFar, nullptr, 0, TalkDistance), Go(EWhen::Said, TEXT("Round")) } },
			{ .Id = TEXT("Round"), .Acts = { { .Role = 0, .Move = EMove::BehindFarmer } }, .Exits = { Go(EWhen::Arrived, TEXT("Pat")) }, .Seconds = 12.f },
			{ .Id = TEXT("Pat"), .Effects = { { .Kind = EDo::Nudge, .Role = 0 }, { .Kind = EDo::SetMark, .Role = 0, .Mark = EVillageMark::Note } },
				.Acts = { { .Role = 0, .Move = EMove::Stay } }, .Cues = { { 0, TEXT("Pat") } }, .Exits = { Go(EWhen::Said, TEXT("Leave")) } },
			{ .Id = TEXT("Leave"), .Acts = { { .Role = 0, .Move = EMove::AwayFromFarmer } }, .Exits = { End(EWhen::Waited, TEXT("Left"), INDEX_NONE, 0.0, 3.f) }, .bWithoutFarmer = true },
		};
		return Happening;
	}

	// Somebody who sees the farmer's back finds the day a good one.
	FHappening MakeNoteSmile()
	{
		FHappening Happening;
		Happening.Id = TEXT("NoteSmile");
		Happening.Mark = EVillageMark::Note;
		Happening.MostPerDay = 4;
		Happening.bOncePerPerson = true;
		Happening.MostReach = 700.0;
		Happening.LeastQuiet = 12.f;
		Happening.Roles = { { .bNotMarked = true } };
		Happening.Steps = {
			{ .Id = TEXT("Look"), .Acts = { { .Role = 0, .Move = EMove::Stay, .Look = ELook::Farmer } }, .Cues = { { 0, TEXT("Smile") } },
				.Exits = { End(EWhen::Said, TEXT("Seen")) } },
		};
		return Happening;
	}

	// Two put their heads together.
	FHappening MakeNoteWhisper()
	{
		FHappening Happening;
		Happening.Id = TEXT("NoteWhisper");
		Happening.Themes = 4;
		Happening.Mark = EVillageMark::Note;
		Happening.MostPerDay = 2;
		Happening.MostReach = 1000.0;
		Happening.LeastQuiet = 15.f;
		Happening.Roles = { { .Likes = { EVillagerTrait::Gossip }, .bNotMarked = true }, { .bNotMarked = true } };
		Happening.Steps = {
			{ .Id = TEXT("Meet"), .Acts = { { .Role = 0, .Move = EMove::ToRole, .Target = 1 }, { .Role = 1, .Move = EMove::Stay, .Look = ELook::Farmer } },
				.Exits = { Go(EWhen::Arrived, TEXT("Whisper"), 0) }, .Seconds = 15.f },
			{ .Id = TEXT("Whisper"), .Acts = { { .Role = 0, .Move = EMove::Stay, .Look = ELook::Farmer }, { .Role = 1, .Move = EMove::Stay, .Look = ELook::Farmer } },
				.Cues = { { 0, TEXT("Ask") }, { 1, TEXT("Reply") } }, .Exits = { End(EWhen::Said, TEXT("Seen")) } },
		};
		return Happening;
	}

	// Whoever did it is asked nothing and answers anyway.
	FHappening MakeNoteInnocent()
	{
		FHappening Happening;
		Happening.Id = TEXT("NoteInnocent");
		Happening.Mark = EVillageMark::Note;
		Happening.AfterOthers = 1;
		Happening.MostReach = 600.0;
		Happening.Roles = { { .bMarked = true } };
		Happening.Steps = {
			{ .Id = TEXT("Look"), .Acts = { { .Role = 0, .Move = EMove::Stay, .Look = ELook::Farmer } }, .Cues = { { 0, TEXT("Innocent") } },
				.Exits = { End(EWhen::Said, TEXT("Seen")) } },
		};
		return Happening;
	}

	// Now and then somebody does as they are told. A stumble, and nothing more.
	FHappening MakeNoteKick()
	{
		FHappening Happening;
		Happening.Id = TEXT("NoteKick");
		Happening.Mark = EVillageMark::Note;
		Happening.AfterOthers = 1;
		Happening.ChancePerDay = 0.6f;
		Happening.MostReach = 1000.0;
		Happening.LeastStill = 1.f;
		Happening.Roles = {
			{ .Likes = { EVillagerTrait::Cheerful, EVillagerTrait::Grumpy, EVillagerTrait::Proud }, .Dislikes = { EVillagerTrait::Shy }, .bNotMarked = true, .LeastPoints = 0 },
		};
		Happening.Steps = {
			{ .Id = TEXT("Sneak"), .Acts = { { .Role = 0, .Move = EMove::BehindFarmer } }, .Exits = { Go(EWhen::Arrived, TEXT("Kick")) }, .Seconds = 15.f },
			{ .Id = TEXT("Kick"), .Effects = { { .Kind = EDo::Nudge, .Role = 0 }, { .Kind = EDo::KickFarmer, .Role = 0 } },
				.Acts = { { .Role = 0, .Move = EMove::Stay } }, .Cues = { { 0, TEXT("Sorry") } }, .Exits = { Go(EWhen::Said, TEXT("Leave")) } },
			{ .Id = TEXT("Leave"), .Acts = { { .Role = 0, .Move = EMove::AwayFromFarmer, .bRun = true } },
				.Exits = { End(EWhen::Waited, TEXT("Kicked"), INDEX_NONE, 0.0, 4.f) }, .bWithoutFarmer = true },
		};
		return Happening;
	}

	// Somebody kind takes it off and says something about the weather.
	FHappening MakeNotePeel()
	{
		FHappening Happening;
		Happening.Id = TEXT("NotePeel");
		Happening.Mark = EVillageMark::Note;
		Happening.AfterOthers = 3;
		Happening.ChancePerDay = 0.75f;
		Happening.MostReach = 1200.0;
		Happening.LeastStill = 1.f;
		Happening.Roles = {
			{ .Likes = { EVillagerTrait::Shy, EVillagerTrait::Superstitious }, .Dislikes = { EVillagerTrait::Grumpy }, .bFriend = true, .bNotMarked = true, .LeastPoints = 0 },
		};
		Happening.Steps = {
			{ .Id = TEXT("Come"), .Acts = { { .Role = 0, .Move = EMove::ToFarmer } }, .Exits = { Go(EWhen::Arrived, TEXT("Ask")) } },
			{ .Id = TEXT("Ask"), .Acts = { { .Role = 0, .Move = EMove::Stay } }, .Cues = { { 0, TEXT("Hold") } },
				.Exits = { End(EWhen::FarmerFar, nullptr, 0, TalkDistance), Go(EWhen::Said, TEXT("Round")) } },
			{ .Id = TEXT("Round"), .Acts = { { .Role = 0, .Move = EMove::BehindFarmer } }, .Exits = { Go(EWhen::Arrived, TEXT("Peel")) }, .Seconds = 12.f },
			{ .Id = TEXT("Peel"),
				.Effects = { { .Kind = EDo::Nudge, .Role = 0 }, { .Kind = EDo::ClearMark, .Mark = EVillageMark::Note }, { .Kind = EDo::Amend, .Happening = TEXT("KickMe"), .Ending = TEXT("Peeled") } },
				.Acts = { { .Role = 0, .Move = EMove::Stay } }, .Cues = { { 0, TEXT("Peel") } }, .Exits = { End(EWhen::Said, TEXT("Peeled")) }, .bWithoutFarmer = true },
		};
		return Happening;
	}

	/* The others. Each has a shape of its own: what the farmer can do, or need not do, is never the same twice. */

	// A chase after a small thing. The farmer can catch it, or watch.
	FHappening MakeRunawayHat()
	{
		constexpr double CatchDistance = 110.0;
		FHappening Happening;
		Happening.Id = TEXT("RunawayHat");
		Happening.Skies = { EVillagerSky::Dry };
		Happening.MostReach = 1300.0;
		Happening.Roles = { { .Likes = { EVillagerTrait::Proud, EVillagerTrait::Grumpy } } };
		const auto Chase = [&Happening](const TCHAR* InId, const TCHAR* InCue, const TCHAR* InNext)
		{
			Happening.Steps.Add({ .Id = InId, .Effects = { { .Kind = EDo::BlowProp, .Role = 0 } }, .Acts = { { .Role = 0, .Move = EMove::ToProp, .bRun = true } }, .Cues = { { 0, InCue } },
				.Exits = { Go(EWhen::FarmerOnProp, TEXT("Caught"), INDEX_NONE, CatchDistance), Go(EWhen::Arrived, InNext, 0) } });
		};
		Happening.Steps.Add({ .Id = TEXT("Gust"), .Effects = { { .Kind = EDo::DropProp, .Role = 0, .Prop = EHappeningProp::Hat } }, .Acts = { { .Role = 0, .Move = EMove::Stay, .Look = ELook::Prop } },
			.Exits = { Go(EWhen::Waited, TEXT("Chase"), INDEX_NONE, 0.0, 0.3f) } });
		Chase(TEXT("Chase"), TEXT("Oh"), TEXT("Again"));
		Chase(TEXT("Again"), TEXT("Again"), TEXT("Third"));
		Chase(TEXT("Third"), TEXT("Again"), TEXT("Own"));
		Happening.Steps.Add({ .Id = TEXT("Own"), .Effects = { { .Kind = EDo::TakeProp }, { .Kind = EDo::Nudge, .Role = 0 } }, .Acts = { { .Role = 0, .Move = EMove::Stay } }, .Cues = { { 0, TEXT("Own") } },
			.Exits = { End(EWhen::Said, TEXT("Own")) } });
		Happening.Steps.Add({ .Id = TEXT("Caught"), .Effects = { { .Kind = EDo::TakeProp }, { .Kind = EDo::Hearts, .Role = 0, .Amount = SmallThanks } },
			.Acts = { { .Role = 0, .Move = EMove::ToFarmer, .bRun = true } }, .Exits = { Go(EWhen::Arrived, TEXT("Thanks"), 0) } });
		Happening.Steps.Add({ .Id = TEXT("Thanks"), .Acts = { { .Role = 0, .Move = EMove::Stay } }, .Cues = { { 0, TEXT("Thanks") } }, .Exits = { End(EWhen::Said, TEXT("Caught")) } });
		return Happening;
	}

	// Somebody loses a purse and does not notice. Nobody tells the farmer what to do with it.
	FHappening MakeDroppedPurse()
	{
		constexpr double PickDistance = 95.0;
		FHappening Happening;
		Happening.Id = TEXT("DroppedPurse");
		Happening.RestDays = 28;
		Happening.MostReach = 1500.0;
		Happening.LeastStill = 1.f;
		Happening.Roles = { { .Likes = { EVillagerTrait::Cheerful, EVillagerTrait::Gossip } }, { .Likes = { EVillagerTrait::Shy } } };
		Happening.Steps = {
			{ .Id = TEXT("Pass"), .Acts = { { .Role = 0, .Move = EMove::PastFarmer }, { .Role = 1, .Move = EMove::OwnWay } },
				.Exits = { Go(EWhen::FarmerNear, TEXT("Drop"), 0, 260.0), Go(EWhen::Arrived, TEXT("Drop"), 0) } },
			{ .Id = TEXT("Drop"), .Effects = { { .Kind = EDo::DropProp, .Role = 0, .Prop = EHappeningProp::Purse } }, .Cues = { { 0, TEXT("Busy") } },
				.Exits = { Go(EWhen::FarmerOnProp, TEXT("Picked"), INDEX_NONE, PickDistance), Go(EWhen::Waited, TEXT("Neighbour"), INDEX_NONE, 0.0, 40.f) }, .Seconds = 60.f },
			{ .Id = TEXT("Picked"),
				.Effects = { { .Kind = EDo::TakeProp }, { .Kind = EDo::SetMark, .Role = 0, .Mark = EVillageMark::Purse }, { .Kind = EDo::Coins, .Amount = VillageHappenings::PurseCoins },
					{ .Kind = EDo::Tell, .Text = LOCTEXT("PurseFound", "A purse with a few coins in it. {First} has just walked by here") } },
				.Acts = { { .Role = 0, .Move = EMove::OwnWay } }, .Exits = { End(EWhen::Waited, TEXT("Kept"), INDEX_NONE, 0.0, 1.f) }, .bWithoutFarmer = true },
			{ .Id = TEXT("Neighbour"), .Acts = { { .Role = 0, .Move = EMove::Stay }, { .Role = 1, .Move = EMove::ToProp } }, .Exits = { Go(EWhen::Arrived, TEXT("Found"), 1) } },
			{ .Id = TEXT("Found"), .Effects = { { .Kind = EDo::TakeProp }, { .Kind = EDo::Nudge, .Role = 1 } }, .Acts = { { .Role = 1, .Move = EMove::ToRole, .Target = 0 } }, .Cues = { { 1, TEXT("Found") } },
				.Exits = { Go(EWhen::Arrived, TEXT("Give"), 1) }, .bWithoutFarmer = true },
			{ .Id = TEXT("Give"), .Acts = { { .Role = 0, .Move = EMove::Stay, .Target = 1 }, { .Role = 1, .Move = EMove::Stay, .Target = 0 } }, .Cues = { { 1, TEXT("Give") }, { 0, TEXT("Thanks") } },
				.Exits = { End(EWhen::Said, TEXT("Neighbour")) }, .bWithoutFarmer = true },
		};
		return Happening;
	}

	// The owner looks for the purse where the farmer can hear it. No question, no reproach.
	FHappening MakePurseSearch()
	{
		FHappening Happening;
		Happening.Id = TEXT("PurseSearch");
		Happening.Mark = EVillageMark::Purse;
		Happening.MostPerDay = 3;
		Happening.MostReach = 900.0;
		Happening.LeastQuiet = 15.f;
		Happening.Roles = { { .bMarked = true } };
		Happening.Steps = {
			{ .Id = TEXT("Search"), .Acts = { { .Role = 0, .Move = EMove::Stay } }, .Cues = { { 0, TEXT("Search") } }, .Exits = { End(EWhen::Said, TEXT("Asked")) } },
		};
		return Happening;
	}

	FHappening MakePurseBack()
	{
		FHappening Happening;
		Happening.Id = TEXT("PurseBack");
		Happening.Mark = EVillageMark::Purse;
		Happening.Offer = LOCTEXT("PurseBack", "Give the purse back");
		Happening.OfferDescription = LOCTEXT("PurseBackDesc", "With every coin that was in it");
		Happening.OfferCoins = VillageHappenings::PurseCoins;
		Happening.Roles = { { .bMarked = true } };
		Happening.Steps = {
			{ .Id = TEXT("Give"),
				.Effects = { { .Kind = EDo::Coins, .Amount = -VillageHappenings::PurseCoins }, { .Kind = EDo::ClearMark, .Mark = EVillageMark::Purse },
					{ .Kind = EDo::Hearts, .Role = 0, .Amount = VillageHappenings::PurseThanks }, { .Kind = EDo::Amend, .Happening = TEXT("DroppedPurse"), .Ending = TEXT("Returned") } },
				.Acts = { { .Role = 0, .Move = EMove::Stay } }, .Cues = { { 0, TEXT("Thanks") } }, .Exits = { End(EWhen::Said, TEXT("Returned")) }, .bWithoutFarmer = true },
		};
		return Happening;
	}

	// Two who cannot agree make the farmer their judge. Whoever walks off has answered as well.
	FHappening MakeSettleThis()
	{
		constexpr double HearDistance = 900.0;
		FHappening Happening;
		Happening.Id = TEXT("SettleThis");
		Happening.MostReach = 900.0;
		Happening.Themes = 4;
		Happening.Roles = {
			{ .Likes = { EVillagerTrait::Proud, EVillagerTrait::Grumpy, EVillagerTrait::Superstitious } },
			{ .Likes = { EVillagerTrait::Proud, EVillagerTrait::Grumpy }, .Tie = EVillagerTie::Rivals },
		};
		const auto Answer = LOCTEXT("SettleDesc", "They will both remember it");
		Happening.Steps = {
			{ .Id = TEXT("Meet"), .Acts = { { .Role = 0, .Move = EMove::ToRole, .Target = 1 }, { .Role = 1, .Move = EMove::Stay, .Target = 0 } }, .Exits = { Go(EWhen::Arrived, TEXT("Quarrel"), 0) } },
			{ .Id = TEXT("Quarrel"), .Acts = { { .Role = 0, .Move = EMove::Stay, .Target = 1 }, { .Role = 1, .Move = EMove::Stay, .Target = 0 } }, .Cues = { { 0, TEXT("Claim") }, { 1, TEXT("Counter") } },
				.Exits = { Go(EWhen::Said, TEXT("Ask")) } },
			{ .Id = TEXT("Ask"), .Acts = { { .Role = 0, .Move = EMove::Stay }, { .Role = 1, .Move = EMove::Stay } }, .Cues = { { 0, TEXT("Ask") } },
				.Offers = { { 0, LOCTEXT("SettleFirst", "{First} is right"), Answer, TEXT("First") }, { 1, LOCTEXT("SettleSecond", "{Second} is right"), Answer, TEXT("Second") },
					{ 0, LOCTEXT("SettleBoth", "You are both right"), Answer, TEXT("Both") }, { 1, LOCTEXT("SettleBoth", "You are both right"), Answer, TEXT("Both") } },
				.Exits = { Go(EWhen::FarmerFar, TEXT("Alone"), 0, HearDistance), Go(EWhen::Waited, TEXT("Alone"), INDEX_NONE, 0.0, 40.f) }, .Seconds = 60.f },
			{ .Id = TEXT("First"), .Effects = { { .Kind = EDo::Hearts, .Role = 0, .Amount = SmallThanks } }, .Cues = { { 0, TEXT("Win") }, { 1, TEXT("Lose") } }, .Exits = { End(EWhen::Said, TEXT("First")) } },
			{ .Id = TEXT("Second"), .Effects = { { .Kind = EDo::Hearts, .Role = 1, .Amount = SmallThanks } }, .Cues = { { 1, TEXT("Win") }, { 0, TEXT("Lose") } }, .Exits = { End(EWhen::Said, TEXT("Second")) } },
			{ .Id = TEXT("Both"), .Effects = { { .Kind = EDo::Hearts, .Role = 0, .Amount = SmallThanks / 2 }, { .Kind = EDo::Hearts, .Role = 1, .Amount = SmallThanks / 2 } },
				.Cues = { { 0, TEXT("Both") }, { 1, TEXT("BothToo") } }, .Exits = { End(EWhen::Said, TEXT("Both")) } },
			{ .Id = TEXT("Alone"), .Acts = { { .Role = 0, .Move = EMove::Stay, .Target = 1 }, { .Role = 1, .Move = EMove::Stay, .Target = 0 } }, .Cues = { { 0, TEXT("Alone") }, { 1, TEXT("AloneToo") } },
				.Exits = { End(EWhen::Said, TEXT("Nobody")) }, .bWithoutFarmer = true },
		};
		return Happening;
	}

	// Somebody says a poem to nobody. It goes on for as long as they think so.
	FHappening MakeRehearsal()
	{
		constexpr double ShyDistance = 330.0;
		FHappening Happening;
		Happening.Id = TEXT("Rehearsal");
		Happening.LeastReach = 550.0;
		Happening.MostReach = 1500.0;
		Happening.Themes = 3;
		Happening.Roles = { { .Secret = EVillagerSecret::WritesPoems } };
		Happening.Steps = {
			{ .Id = TEXT("Poem"), .Acts = { { .Role = 0, .Move = EMove::Stay, .Look = ELook::Well } }, .Cues = { { 0, TEXT("One") }, { 0, TEXT("Two") }, { 0, TEXT("Three") }, { 0, TEXT("Four") } },
				.Exits = { Go(EWhen::FarmerNear, TEXT("Caught"), 0, ShyDistance), Go(EWhen::Said, TEXT("After")) }, .Seconds = 60.f },
			{ .Id = TEXT("After"), .Effects = { { .Kind = EDo::Nudge, .Role = 0 } }, .Cues = { { 0, TEXT("After") } }, .Exits = { End(EWhen::Said, TEXT("Heard")) } },
			{ .Id = TEXT("Caught"), .Acts = { { .Role = 0, .Move = EMove::Stay, .Look = ELook::Farmer } }, .Cues = { { 0, TEXT("Caught") } }, .Exits = { End(EWhen::Said, TEXT("Caught")) } },
		};
		return Happening;
	}

	// One looks into the well, then two, then three. To stand with them is all there is to do.
	FHappening MakeWellStare()
	{
		constexpr double JoinDistance = 430.0;
		FHappening Happening;
		Happening.Id = TEXT("WellStare");
		Happening.LeastToWell = 500.0;
		Happening.MostToWell = 2300.0;
		Happening.Themes = 3;
		Happening.Roles = { { .Likes = { EVillagerTrait::Superstitious, EVillagerTrait::Shy } }, { .Likes = { EVillagerTrait::Gossip } }, { .Likes = { EVillagerTrait::Cheerful, EVillagerTrait::Grumpy } } };
		Happening.Steps = {
			{ .Id = TEXT("One"), .Acts = { { .Role = 0, .Move = EMove::ToWell }, { .Role = 1, .Move = EMove::OwnWay }, { .Role = 2, .Move = EMove::OwnWay } }, .Exits = { Go(EWhen::Arrived, TEXT("Two"), 0) } },
			{ .Id = TEXT("Two"), .Acts = { { .Role = 1, .Move = EMove::ToWell } }, .Cues = { { 0, TEXT("Hm") } }, .Exits = { Go(EWhen::Arrived, TEXT("Three"), 1) } },
			{ .Id = TEXT("Three"), .Acts = { { .Role = 2, .Move = EMove::ToWell } }, .Cues = { { 1, TEXT("What") }, { 0, TEXT("Hush") } }, .Exits = { Go(EWhen::Arrived, TEXT("All"), 2) } },
			{ .Id = TEXT("All"), .Cues = { { 2, TEXT("Me") } },
				.Exits = { Go(EWhen::FarmerStill, TEXT("Joined"), INDEX_NONE, JoinDistance, 3.f), Go(EWhen::Waited, TEXT("Alone"), INDEX_NONE, 0.0, 28.f) }, .Seconds = 40.f },
			{ .Id = TEXT("Joined"), .Effects = { { .Kind = EDo::Hearts, .Role = 0, .Amount = SmallThanks } }, .Cues = { { 1, TEXT("Farmer") }, { 0, TEXT("Truth") }, { 2, TEXT("Groan") } },
				.Exits = { End(EWhen::Said, TEXT("Joined")) } },
			{ .Id = TEXT("Alone"), .Cues = { { 2, TEXT("Ask") }, { 0, TEXT("Truth") }, { 1, TEXT("Groan") } }, .Exits = { End(EWhen::Said, TEXT("Alone")) } },
		};
		return Happening;
	}

	// Somebody would rather not walk home alone, and would rather not say so.
	FHappening MakeWalkHome()
	{
		FHappening Happening;
		Happening.Id = TEXT("WalkHome");
		// On many days they are indoors by six.
		Happening.FromHour = 17.4f;
		Happening.ToHour = 19.8f;
		Happening.MostReach = 1800.0;
		Happening.LeastStill = 1.f;
		Happening.Roles = { { .Secret = EVillagerSecret::FearsDark } };
		Happening.Steps = {
			{ .Id = TEXT("Come"), .Acts = { { .Role = 0, .Move = EMove::ToFarmer } }, .Exits = { Go(EWhen::Arrived, TEXT("Ask")) } },
			{ .Id = TEXT("Ask"), .Acts = { { .Role = 0, .Move = EMove::Stay } }, .Cues = { { 0, TEXT("Ask") } },
				.Offers = { { 0, LOCTEXT("WalkYes", "Walk {First} home"), LOCTEXT("WalkYesDesc", "Stay close: they stop when you do not come"), TEXT("Walk") },
					{ 0, LOCTEXT("WalkNo", "Not tonight"), LOCTEXT("WalkNoDesc", "They will manage"), TEXT("No") } },
				.Exits = { Go(EWhen::FarmerFar, TEXT("No"), 0, 800.0), Go(EWhen::Waited, TEXT("No"), INDEX_NONE, 0.0, 30.f) }, .Seconds = 40.f },
			{ .Id = TEXT("Walk"), .Acts = { { .Role = 0, .Move = EMove::HomeWithFarmer } }, .Cues = { { 0, TEXT("Way") }, { 0, TEXT("Noise") }, { 0, TEXT("Way") } },
				.Exits = { Go(EWhen::Arrived, TEXT("Home"), 0), Go(EWhen::FarmerFar, TEXT("No"), 0, 1600.0) }, .Seconds = 110.f },
			{ .Id = TEXT("Home"), .Effects = { { .Kind = EDo::Hearts, .Role = 0, .Amount = BigThanks } }, .Acts = { { .Role = 0, .Move = EMove::Stay } }, .Cues = { { 0, TEXT("Home") } },
				.Exits = { End(EWhen::Said, TEXT("Home")) } },
			{ .Id = TEXT("No"), .Acts = { { .Role = 0, .Move = EMove::Stay } }, .Cues = { { 0, TEXT("No") } }, .Exits = { End(EWhen::Said, TEXT("Alone")) }, .bWithoutFarmer = true },
		};
		return Happening;
	}

	// A small thing about the farmer grows from mouth to mouth until it comes back to them.
	FHappening MakeRumour()
	{
		FHappening Happening;
		Happening.Id = TEXT("Rumour");
		Happening.MostReach = 1100.0;
		Happening.Themes = 4;
		Happening.Roles = { { .Likes = { EVillagerTrait::Gossip } }, { .Dislikes = { EVillagerTrait::Shy } }, { .Likes = { EVillagerTrait::Superstitious, EVillagerTrait::Cheerful } } };
		Happening.Steps = {
			{ .Id = TEXT("Go"), .Acts = { { .Role = 0, .Move = EMove::ToRole, .Target = 1 }, { .Role = 1, .Move = EMove::Stay, .Target = 0 }, { .Role = 2, .Move = EMove::Stay } },
				.Exits = { Go(EWhen::Arrived, TEXT("First"), 0) } },
			{ .Id = TEXT("First"), .Acts = { { .Role = 0, .Move = EMove::Stay, .Target = 1 } }, .Cues = { { 0, TEXT("Small") }, { 1, TEXT("Really") } }, .Exits = { Go(EWhen::Said, TEXT("GoOn")) } },
			{ .Id = TEXT("GoOn"), .Acts = { { .Role = 0, .Move = EMove::OwnWay }, { .Role = 1, .Move = EMove::ToRole, .Target = 2 }, { .Role = 2, .Move = EMove::Stay, .Target = 1 } },
				.Exits = { Go(EWhen::Arrived, TEXT("Second"), 1) } },
			{ .Id = TEXT("Second"), .Acts = { { .Role = 1, .Move = EMove::Stay, .Target = 2 } }, .Cues = { { 1, TEXT("Bigger") }, { 2, TEXT("Really") } }, .Exits = { Go(EWhen::Said, TEXT("ToFarmer")) } },
			{ .Id = TEXT("ToFarmer"), .Acts = { { .Role = 1, .Move = EMove::OwnWay }, { .Role = 2, .Move = EMove::ToFarmer } }, .Exits = { Go(EWhen::Arrived, TEXT("Third"), 2) } },
			{ .Id = TEXT("Third"), .Acts = { { .Role = 2, .Move = EMove::Stay } }, .Cues = { { 2, TEXT("Biggest") } },
				.Offers = { { 2, LOCTEXT("RumourTrue", "Tell what really happened"), LOCTEXT("RumourTrueDesc", "It is less exciting"), TEXT("True") },
					{ 2, LOCTEXT("RumourLegend", "Say it is all true"), LOCTEXT("RumourLegendDesc", "And a little more"), TEXT("Legend") } },
				.Exits = { End(EWhen::FarmerFar, TEXT("Spread"), 2, 900.0), End(EWhen::Waited, TEXT("Spread"), INDEX_NONE, 0.0, 25.f) }, .Seconds = 40.f },
			{ .Id = TEXT("True"), .Cues = { { 2, TEXT("True") } }, .Exits = { End(EWhen::Said, TEXT("True")) } },
			{ .Id = TEXT("Legend"), .Cues = { { 2, TEXT("Legend") } }, .Exits = { End(EWhen::Said, TEXT("Legend")) } },
		};
		return Happening;
	}

	// For once it is not about the farmer. They can clap too.
	FHappening MakeApplause()
	{
		FHappening Happening;
		Happening.Id = TEXT("Applause");
		Happening.MostReach = 1000.0;
		Happening.Themes = 4;
		Happening.Roles = { { .Likes = { EVillagerTrait::Shy, EVillagerTrait::Proud } }, { .Likes = { EVillagerTrait::Cheerful }, .Tie = EVillagerTie::OldFriends }, { .Likes = { EVillagerTrait::Cheerful, EVillagerTrait::Gossip } } };
		const FHappeningAct Watch1{ .Role = 1, .Move = EMove::Stay, .Target = 0 };
		const FHappeningAct Watch2{ .Role = 2, .Move = EMove::Stay, .Target = 0 };
		Happening.Steps = {
			{ .Id = TEXT("Gather"), .Acts = { { .Role = 0, .Move = EMove::Stay, .Target = 1 }, { .Role = 1, .Move = EMove::ToRole, .Target = 0 }, { .Role = 2, .Move = EMove::ToRole, .Target = 0 } },
				.Exits = { Go(EWhen::Arrived, TEXT("Tell")) } },
			{ .Id = TEXT("Tell"), .Acts = { Watch1, Watch2 }, .Cues = { { 0, TEXT("Did") } }, .Exits = { Go(EWhen::Said, TEXT("Clap")) } },
			{ .Id = TEXT("Clap"), .Effects = { { .Kind = EDo::Nudge, .Role = 1 }, { .Kind = EDo::Nudge, .Role = 2 } }, .Cues = { { 1, TEXT("Cheer") }, { 2, TEXT("CheerToo") } },
				.Offers = { { 0, LOCTEXT("ClapToo", "Clap too"), LOCTEXT("ClapTooDesc", "It costs nothing"), TEXT("Join") } }, .Exits = { End(EWhen::Waited, TEXT("Clapped"), INDEX_NONE, 0.0, 18.f) } },
			{ .Id = TEXT("Join"), .Effects = { { .Kind = EDo::Hearts, .Role = 0, .Amount = SmallThanks }, { .Kind = EDo::Nudge, .Role = 0 } }, .Acts = { { .Role = 0, .Move = EMove::Stay } }, .Cues = { { 0, TEXT("Bow") } },
				.Exits = { End(EWhen::Said, TEXT("Joined")) } },
		};
		return Happening;
	}

	// First at the well.
	FHappening MakeRace()
	{
		constexpr double FinishDistance = 360.0;
		FHappening Happening;
		Happening.Id = TEXT("Race");
		Happening.LeastToWell = 1300.0;
		Happening.MostToWell = 4000.0;
		Happening.MostReach = 1500.0;
		Happening.LeastStill = 1.f;
		Happening.Roles = { { .Likes = { EVillagerTrait::Cheerful, EVillagerTrait::Proud }, .Dislikes = { EVillagerTrait::Shy } } };
		Happening.Steps = {
			{ .Id = TEXT("Come"), .Acts = { { .Role = 0, .Move = EMove::ToFarmer } }, .Exits = { Go(EWhen::Arrived, TEXT("Dare")) } },
			{ .Id = TEXT("Dare"), .Acts = { { .Role = 0, .Move = EMove::Stay } }, .Cues = { { 0, TEXT("Dare") } },
				.Offers = { { 0, LOCTEXT("RaceYes", "Race to the well"), LOCTEXT("RaceYesDesc", "They count to three first"), TEXT("Ready") }, { 0, LOCTEXT("RaceNo", "Not today"), LOCTEXT("RaceNoDesc", "They will go on their own"), TEXT("No") } },
				.Exits = { Go(EWhen::FarmerFar, TEXT("No"), 0, 700.0), Go(EWhen::Waited, TEXT("No"), INDEX_NONE, 0.0, 25.f) }, .Seconds = 40.f },
			{ .Id = TEXT("Ready"), .Acts = { { .Role = 0, .Move = EMove::Stay, .Look = ELook::Well } }, .Cues = { { 0, TEXT("Count") } }, .Exits = { Go(EWhen::Said, TEXT("Run")) } },
			{ .Id = TEXT("Run"), .Acts = { { .Role = 0, .Move = EMove::ToWell, .bRun = true } }, .Cues = { { 0, TEXT("Go") } },
				.Exits = { Go(EWhen::FarmerNear, TEXT("Won"), INDEX_NONE, FinishDistance), Go(EWhen::Arrived, TEXT("Lost"), 0) }, .Seconds = 60.f, .bWithoutFarmer = true },
			{ .Id = TEXT("Won"), .Effects = { { .Kind = EDo::Hearts, .Role = 0, .Amount = SmallThanks } }, .Cues = { { 0, TEXT("Won") } }, .Exits = { End(EWhen::Said, TEXT("Won")) } },
			{ .Id = TEXT("Lost"), .Effects = { { .Kind = EDo::Hearts, .Role = 0, .Amount = SmallThanks } }, .Acts = { { .Role = 0, .Move = EMove::Stay } }, .Cues = { { 0, TEXT("Lost") } },
				.Exits = { End(EWhen::Said, TEXT("Lost")) }, .bWithoutFarmer = true },
			{ .Id = TEXT("No"), .Acts = { { .Role = 0, .Move = EMove::Stay } }, .Cues = { { 0, TEXT("No") } }, .Exits = { End(EWhen::Said, TEXT("Nobody")) }, .bWithoutFarmer = true },
		};
		return Happening;
	}

	// Somebody has the hiccups for the rest of the day, unless a farmer comes running at them.
	FHappening MakeHiccups()
	{
		FHappening Happening;
		Happening.Id = TEXT("Hiccups");
		Happening.ToHour = 16.f;
		Happening.MostReach = 900.0;
		Happening.Roles = { { .Dislikes = { EVillagerTrait::Shy } } };
		Happening.Steps = {
			{ .Id = TEXT("Begin"), .Effects = { { .Kind = EDo::Nudge, .Role = 0 }, { .Kind = EDo::SetMark, .Role = 0, .Mark = EVillageMark::Hiccups } }, .Acts = { { .Role = 0, .Move = EMove::Stay } },
				.Cues = { { 0, TEXT("Begin") }, { 0, TEXT("Explain") } }, .Exits = { End(EWhen::Said, TEXT("Had")) }, .bWithoutFarmer = true },
		};
		return Happening;
	}

	FHappening MakeHic()
	{
		constexpr double ScareDistance = 280.0;
		const auto Scared = Go(EWhen::FarmerRushes, TEXT("Scare"), 0, ScareDistance);
		FHappening Happening;
		Happening.Id = TEXT("Hic");
		Happening.Mark = EVillageMark::Hiccups;
		Happening.MostPerDay = 10;
		Happening.MostReach = 1100.0;
		Happening.LeastQuiet = 6.f;
		Happening.Roles = { { .bMarked = true } };
		Happening.Steps = {
			{ .Id = TEXT("Hic"), .Effects = { { .Kind = EDo::Nudge, .Role = 0 } }, .Acts = { { .Role = 0, .Move = EMove::OwnWay } }, .Cues = { { 0, TEXT("Hic") } }, .Exits = { Scared, Go(EWhen::Said, TEXT("Wait")) } },
			{ .Id = TEXT("Wait"), .Exits = { Scared, End(EWhen::Waited, TEXT("Hic"), INDEX_NONE, 0.0, 9.f) } },
			{ .Id = TEXT("Scare"),
				.Effects = { { .Kind = EDo::Nudge, .Role = 0 }, { .Kind = EDo::ClearMark, .Mark = EVillageMark::Hiccups }, { .Kind = EDo::Hearts, .Role = 0, .Amount = SmallThanks },
					{ .Kind = EDo::Amend, .Happening = TEXT("Hiccups"), .Ending = TEXT("Cured") } },
				.Acts = { { .Role = 0, .Move = EMove::Stay } }, .Cues = { { 0, TEXT("Fright") }, { 0, TEXT("Cured") } }, .Exits = { End(EWhen::Said, TEXT("Cured")) }, .bWithoutFarmer = true },
		};
		return Happening;
	}

	// Something has sat down on the farmer's hat. To do nothing is the whole answer.
	FHappening MakeHoldStill()
	{
		FHappening Happening;
		Happening.Id = TEXT("HoldStill");
		Happening.Skies = { EVillagerSky::Dry };
		Happening.ToHour = 18.f;
		Happening.MostReach = 1200.0;
		Happening.LeastStill = 3.f;
		Happening.Themes = 3;
		Happening.bPropStays = true;
		Happening.Roles = { { .Likes = { EVillagerTrait::Shy, EVillagerTrait::Cheerful, EVillagerTrait::Superstitious }, .bFriend = true } };
		Happening.Steps = {
			{ .Id = TEXT("Come"), .Acts = { { .Role = 0, .Move = EMove::ToFarmer } }, .Exits = { Go(EWhen::Arrived, TEXT("Hush")) } },
			{ .Id = TEXT("Hush"), .Acts = { { .Role = 0, .Move = EMove::Stay } }, .Cues = { { 0, TEXT("Hush") }, { 0, TEXT("What") }, { 0, TEXT("Wait") } },
				.Exits = { Go(EWhen::FarmerMoves, TEXT("Gone")), Go(EWhen::Said, TEXT("Stayed")) } },
			{ .Id = TEXT("Stayed"), .Effects = { { .Kind = EDo::Hearts, .Role = 0, .Amount = SmallThanks }, { .Kind = EDo::Nudge, .Role = 0 }, { .Kind = EDo::DropProp, .Role = 0, .Prop = EHappeningProp::Flower } },
				.Cues = { { 0, TEXT("Stayed") }, { 0, TEXT("Flower") } }, .Exits = { End(EWhen::Said, TEXT("Stayed")) } },
			{ .Id = TEXT("Gone"), .Cues = { { 0, TEXT("Gone") } }, .Exits = { End(EWhen::Said, TEXT("Moved")) } },
		};
		return Happening;
	}
}


TConstArrayView<FHappening> VillageHappenings::GetBook()
{
	using namespace VillageHappeningBookPrivate;
	static const TArray<FHappening> Book = {
		MakeKickMe(), MakeNoteSmile(), MakeNoteWhisper(), MakeNoteInnocent(), MakeNoteKick(), MakeNotePeel(),
		MakeRunawayHat(), MakeDroppedPurse(), MakePurseSearch(), MakePurseBack(), MakeSettleThis(), MakeRehearsal(), MakeWellStare(), MakeWalkHome(),
		MakeRumour(), MakeApplause(), MakeRace(), MakeHiccups(), MakeHic(), MakeHoldStill(),
	};
	return Book;
}

#undef LOCTEXT_NAMESPACE
