#pragma once

#include "CoreMinimal.h"

#include "VillagePeople.h"

#include "VillageStories.generated.h"

struct FVillageLife;


// A story as it was played in this world: who is in it and how far it is. Saved.
USTRUCT()
struct FVillageStoryRecord
{
	GENERATED_BODY()

	UPROPERTY()
	FName Story;

	// The villagers who play the two roles.
	UPROPERTY()
	int32 First = 0;

	UPROPERTY()
	int32 Second = 0;

	// The step it is at. The number of steps once it is done.
	UPROPERTY()
	int32 Step = 0;

	// When this step began, or when the story ended.
	UPROPERTY()
	int32 StepDay = 0;

	// What the farmer chose last, INDEX_NONE before that. It also decides the ending.
	UPROPERTY()
	int32 Choice = INDEX_NONE;

	UPROPERTY()
	bool bDone = false;
};

enum class EVillageStoryRole : uint8
{
	First,
	Second,
	Witness, // anyone who is not in the story
};

enum class EVillageStoryGoal : uint8
{
	Talk,   // hear what they have to say (their line in VillagerLines.cpp)
	Bring,  // hand over Count of Item
	Gift,   // give them something they like, as any gift
	Choose, // answer one of Answers
	Wait,   // let Days pass
};

// Something the farmer can say or hand over, and what they are told for it.
struct FVillageStoryAnswer
{
	FText Label;
	FText Reply;
};

struct FVillageStoryStep
{
	EVillageStoryGoal Goal = EVillageStoryGoal::Talk;
	EVillageStoryRole Who = EVillageStoryRole::First;
	// The other one of the two will do as well.
	bool bEither = false;

	FName Item;
	int32 Count = 0;
	int32 Days = 0;

	// What to do, for the noticeboard and the panel above the wheel.
	FText Hint;
	// Choose: the answers. Bring: one.
	TArray<FVillageStoryAnswer> Answers;
};

struct FVillageStoryEnding
{
	int32 FirstPoints = 0;
	int32 SecondPoints = 0;
	// What the two are to each other from then on.
	TOptional<EVillagerTie> Tie;
};

// A story without names. Texts may use {First} and {Second}.
struct CHILLFARMGAME_API FVillageStory
{
	// Saved, like the order of the steps: change neither once it was in a build.
	const TCHAR* Id = TEXT("");
	FText Name;

	// Who can play it.
	TOptional<EVillagerTie> Tie;
	int32 FirstHearts = 0;
	int32 SecondHearts = 0;
	// Told again with somebody else as the first. Otherwise once in a world.
	bool bOncePerPerson = false;

	TArray<FVillageStoryStep> Steps;
	// One for each answer of the last choice.
	TArray<FVillageStoryEnding> Endings;
};

// What a villager has to do with a story, for their lines.
struct FVillagerStoryPart
{
	FName Story;
	int32 Step = 0;
	int32 Choice = INDEX_NONE;
	EVillageStoryRole Role = EVillageStoryRole::Witness;
	int32 First = 0;
	int32 Second = 0;
};

// Stories in the village, one at a time. Rules over the book, the people and what was saved.
namespace VillageStories
{
	// Days between the end of a story and the next one.
	inline constexpr int32 RestDays = 5;
	// The step of a story that is over, in FVillagerStoryPart and in lines.
	inline constexpr int32 Done = 1000;

	// All stories there are (VillageStoryBook.cpp).
	CHILLFARMGAME_API TConstArrayView<FVillageStory> GetBook();

	// The people of a world after the stories they have been through. InCount is how many live there.
	CHILLFARMGAME_API FVillageCast GetPeople(int32 InSeed, TConstArrayView<FVillageStoryRecord> InRecords, int32 InCount = VillageSchedule::VillagerCount);

	// The step the farmer is at, null without a running story.
	CHILLFARMGAME_API const FVillageStoryStep* GetStep(TConstArrayView<FVillageStoryRecord> InRecords);
	// The step's goal, when it is this villager's.
	CHILLFARMGAME_API bool IsAt(TConstArrayView<FVillageStoryRecord> InRecords, EVillageStoryGoal InGoal, int32 InVillager);

	// Begins a story that fits, when none is running and the last one is over for some days.
	CHILLFARMGAME_API bool TryStart(FVillageLife& InOutLife, const FVillageCast& InCast, int32 InSeed, int32 InDay, bool bInAnyway = false);
	// Ends the waiting that is over.
	CHILLFARMGAME_API void Update(FVillageLife& InOutLife, int32 InDay);
	// The step is done, with this answer when it was a choice. After the last one the ending comes true.
	CHILLFARMGAME_API void Advance(FVillageLife& InOutLife, int32 InDay, int32 InAnswer = INDEX_NONE);

	// The newest story first.
	CHILLFARMGAME_API TArray<FVillagerStoryPart> GetParts(TConstArrayView<FVillageStoryRecord> InRecords, int32 InVillager);

	// "The ladder: talk to Wren". Empty without a running story.
	CHILLFARMGAME_API FText DescribeStep(TConstArrayView<FVillageStoryRecord> InRecords, const FVillageCast& InCast);
	CHILLFARMGAME_API FText FormatNames(const FText& InText, const FVillageStoryRecord& InRecord, const FVillageCast& InCast);
	// What the farmer is told for the answer to the step just done.
	CHILLFARMGAME_API FText GetReply(TConstArrayView<FVillageStoryRecord> InRecords, const FVillageCast& InCast, int32 InAnswer);
}
