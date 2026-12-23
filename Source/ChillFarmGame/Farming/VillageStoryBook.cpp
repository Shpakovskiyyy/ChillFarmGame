#include "VillageStories.h"

#define LOCTEXT_NAMESPACE "VillageStoryBook"


// The stories themselves. What villagers say in them is in VillagerLines.cpp, by the story's id and the step's number.
//
// A new story needs a line for everybody a step sends the farmer to, and an ending for every answer of its last choice.
// Every village has two rivals and two old friends; any other tie may not be there. Things to bring have to be
// found in every season.
namespace VillageStories
{
	TConstArrayView<FVillageStory> GetBook()
	{
		using EGoal = EVillageStoryGoal;
		using ERole = EVillageStoryRole;
		static const TArray<FVillageStory> Book = {
			// Two rivals, a ladder that never came back, and the farmer in between.
			{
				.Id = TEXT("Ladder"),
				.Name = LOCTEXT("Ladder", "The ladder"),
				.Tie = EVillagerTie::Rivals,
				.FirstHearts = 1,
				.SecondHearts = 1,
				.Steps = {
					{ .Goal = EGoal::Talk, .Who = ERole::First, .Hint = LOCTEXT("Ladder0", "{First} is upset, have a talk") },
					{ .Goal = EGoal::Talk, .Who = ERole::Second, .Hint = LOCTEXT("Ladder1", "hear what {Second} says about it") },
					{ .Goal = EGoal::Bring, .Who = ERole::First, .Item = TEXT("Stone"), .Count = 10, .Hint = LOCTEXT("Ladder2", "bring {First} 10 stone for the wall"),
						.Answers = { { LOCTEXT("LadderStone", "For the wall"), LOCTEXT("LadderStoneReply", "{First}: Now the wall can stand without a ladder. Thank you") } } },
					{ .Goal = EGoal::Bring, .Who = ERole::Second, .Item = TEXT("Wood"), .Count = 10, .Hint = LOCTEXT("Ladder3", "bring {Second} 10 wood"),
						.Answers = { { LOCTEXT("LadderWood", "For a new ladder"), LOCTEXT("LadderWoodReply", "{Second}: One new ladder. Let them say now that I owe them one") } } },
					{ .Goal = EGoal::Choose, .Who = ERole::First, .bEither = true, .Hint = LOCTEXT("Ladder4", "tell {First} or {Second} what you think"),
						.Answers = {
							{ LOCTEXT("LadderFirst", "{First} is right"), LOCTEXT("LadderFirstReply", "The village hears that you side with {First}") },
							{ LOCTEXT("LadderSecond", "{Second} is right"), LOCTEXT("LadderSecondReply", "The village hears that you side with {Second}") },
							{ LOCTEXT("LadderPeace", "Make peace"), LOCTEXT("LadderPeaceReply", "You find the old ladder behind the well. {First} and {Second} laugh until it is dark") },
						} },
				},
				.Endings = { { .FirstPoints = 60 }, { .SecondPoints = 60 }, { .FirstPoints = 40, .SecondPoints = 40, .Tie = EVillagerTie::OldFriends } },
			},

			// One plans a surprise for an old friend, who notices that something is going on.
			{
				.Id = TEXT("Surprise"),
				.Name = LOCTEXT("Surprise", "The surprise"),
				.Tie = EVillagerTie::OldFriends,
				.FirstHearts = 2,
				.SecondHearts = 1,
				.Steps = {
					{ .Goal = EGoal::Talk, .Who = ERole::First, .Hint = LOCTEXT("Surprise0", "{First} is whispering, have a talk") },
					{ .Goal = EGoal::Talk, .Who = ERole::Second, .Hint = LOCTEXT("Surprise1", "find out how {Second} is") },
					{ .Goal = EGoal::Gift, .Who = ERole::Second, .Hint = LOCTEXT("Surprise2", "cheer {Second} up with a gift they like") },
					{ .Goal = EGoal::Choose, .Who = ERole::Second, .Hint = LOCTEXT("Surprise3", "{Second} has a question for you"),
						.Answers = {
							{ LOCTEXT("SurpriseKeep", "Say nothing"), LOCTEXT("SurpriseKeepReply", "{Second}: Hm. You are a bad liar, but a good friend") },
							{ LOCTEXT("SurpriseTell", "Tell the secret"), LOCTEXT("SurpriseTellReply", "{Second}: A party? For me? I will act surprised, I promise") },
						} },
					{ .Goal = EGoal::Wait, .Days = 2, .Hint = LOCTEXT("Surprise4", "the party is in a day or two") },
					{ .Goal = EGoal::Talk, .Who = ERole::First, .Hint = LOCTEXT("Surprise5", "ask {First} how the party was") },
				},
				.Endings = { { .FirstPoints = 50, .SecondPoints = 50 }, { .FirstPoints = 10, .SecondPoints = 30 } },
			},

			// What a villager has always wanted (EVillagerWant), begun at last. Once for each of them.
			{
				.Id = TEXT("Dream"),
				.Name = LOCTEXT("Dream", "An old dream"),
				.FirstHearts = 3,
				.bOncePerPerson = true,
				.Steps = {
					{ .Goal = EGoal::Talk, .Who = ERole::First, .Hint = LOCTEXT("Dream0", "{First} has something on their mind") },
					{ .Goal = EGoal::Bring, .Who = ERole::First, .Item = TEXT("Wood"), .Count = 10, .Hint = LOCTEXT("Dream1", "bring {First} 10 wood to begin with"),
						.Answers = { { LOCTEXT("DreamWood", "To begin with"), LOCTEXT("DreamWoodReply", "{First}: So now I have to do it. Give me a few days") } } },
					{ .Goal = EGoal::Wait, .Days = 3, .Hint = LOCTEXT("Dream2", "{First} is at work, give it a few days") },
					{ .Goal = EGoal::Talk, .Who = ERole::Second, .Hint = LOCTEXT("Dream3", "ask {Second} how {First} is getting on") },
					{ .Goal = EGoal::Choose, .Who = ERole::First, .Hint = LOCTEXT("Dream4", "{First} is in doubt and wants to hear your opinion"),
						.Answers = {
							{ LOCTEXT("DreamGo", "Finish it now"), LOCTEXT("DreamGoReply", "{First}: You are right. If I stop now, I stop for good") },
							{ LOCTEXT("DreamSlow", "Take your time"), LOCTEXT("DreamSlowReply", "{First}: That is a relief. It has waited for years, it can wait a little") },
						} },
					{ .Goal = EGoal::Wait, .Days = 3, .Hint = LOCTEXT("Dream5", "give {First} a few days") },
					{ .Goal = EGoal::Talk, .Who = ERole::First, .Hint = LOCTEXT("Dream6", "see how it went for {First}") },
				},
				.Endings = { { .FirstPoints = 60, .SecondPoints = 10 }, { .FirstPoints = 60, .SecondPoints = 10 } },
			},
		};
		return Book;
	}
}

#undef LOCTEXT_NAMESPACE
