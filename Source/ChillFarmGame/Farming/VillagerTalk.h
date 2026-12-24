#pragma once

#include "CoreMinimal.h"

#include "FarmCalendar.h"
#include "HappeningMemory.h"
#include "VillageMemory.h"
#include "VillageStories.h"
#include "VillagePeople.h"

#include "VillagerTalk.generated.h"


// A line a villager has said to the farmer, and when. Saved, so that they do not repeat themselves.
USTRUCT()
struct FVillagerHeard
{
	GENERATED_BODY()

	UPROPERTY()
	int32 Villager = 0;

	UPROPERTY()
	FName Line;

	UPROPERTY()
	int32 Day = 0;
};

enum class EVillagerSky : uint8
{
	Dry,
	Rain,
	Storm,
	Snow,
};

// Something that is true at the moment of a talk and worth a word.
enum class EVillagerEvent : uint8
{
	FirstMeeting,
	LongAway,
	FestivalToday,
	FestivalSoon,
	OwnBirthday,
	OtherBirthday, // {Birthday} is who
	GiftLately,    // today or yesterday
	OrderOpen,     // their own, {Wanted} is what
	OrderFilled,   // their own, this week
	SoldCrop,      // last night, {Crop} is what
	Donated,
	FarmerTired,
	Morning,
	Evening,
};

// Everything a line can depend on, apart from who says it.
struct CHILLFARMGAME_API FVillagerMoment
{
	int32 Villager = 0;
	int32 Day = 1;
	int32 Hearts = 0;
	EFarmSeason Season = EFarmSeason::Spring;
	EVillagerSky Sky = EVillagerSky::Dry;
	TArray<EVillagerEvent> Events;
	// What they know of the farmer's deeds, the newest first.
	TArray<FVillagerMemory> Memories;
	// Their part in the village's stories, the newest first.
	TArray<FVillagerStoryPart> Stories;
	// The small scenes of the last days, the newest first.
	TArray<FHappeningMemory> Happenings;

	// What the events are about.
	FText Festival;
	int32 DaysToFestival = 0;
	FText Birthday;
	FText Wanted;
	FText Crop;
};

// One thing a villager can say. What is not set does not matter; what is set has to be true.
//
// The text may use {Me}, {Other}, {Festival}, {Days}, {Birthday}, {Wanted} and {Crop}. {Other} is the villager with
// the line's tie, past or want, or simply another one.
//
// A line about a deed is about the newest one that fits. There {Other} is whom it was done for, {Thing} is what they
// got and {Teller}, in Relayed lines only, is who passed it on. Donations and prizes have none of the three.
//
// In a line about a happening {First} and {Second} are the ones who played these roles.
//
// In a line of a story {Other} is the other one of the two. For a witness it is the first, and {Second} the second.
struct CHILLFARMGAME_API FVillagerLine
{
	// Saved: never change the id of a line that was in a build.
	const TCHAR* Id = TEXT("");
	FText Text;

	// Only the one with this job (numbered as in VillageSchedule).
	int32 Villager = INDEX_NONE;
	TOptional<EVillagerTrait> Trait;
	TOptional<EVillagerPast> Past;
	TOptional<EVillagerWant> Want;
	TOptional<EVillagerSecret> Secret;
	TOptional<EVillagerTie> Tie;
	TOptional<EVillagerSky> Sky;
	TOptional<EFarmSeason> Season;
	TOptional<EVillagerEvent> Event;
	TOptional<EVillageDeed> Deed;
	// How they know of the deed. Told lines also do for relayed news.
	EVillagerNews News = EVillagerNews::Own;
	// Gossip about another villager.
	TOptional<EVillagerPast> OtherPast;
	TOptional<EVillagerWant> OtherWant;
	// The id of a story (VillageStoryBook.cpp), the number of its step and the role. INDEX_NONE is any step while the
	// story runs, VillageStories::Done is when it is over. Ties do not count here.
	const TCHAR* Story = nullptr;
	int32 StoryStep = INDEX_NONE;
	EVillageStoryRole StoryRole = EVillageStoryRole::First;
	// Only after this answer of the farmer, INDEX_NONE is any.
	int32 Choice = INDEX_NONE;
	// A small scene in the village that is over.
	FHappeningTopic Topic;
	int32 MinHearts = 0;

	// Not said again for so many days.
	int32 RepeatDays = 14;
	// For what cannot wait.
	int32 Priority = 0;
};

// What villagers say. Pure rules: the moment and what was heard before go in, a line comes out.
namespace VillagerTalk
{
	// After so many new lines in a day a villager has nothing to add and repeats the last one. Stories go on.
	inline constexpr int32 LinesPerDay = 3;

	// All lines there are (VillagerLines.cpp).
	CHILLFARMGAME_API TConstArrayView<FVillagerLine> GetLines();

	CHILLFARMGAME_API bool Fits(const FVillagerLine& InLine, const FVillageCast& InCast, const FVillagerMoment& InMoment);

	// How much a line is about this moment and this person: the highest is said first.
	CHILLFARMGAME_API int32 GetScore(const FVillagerLine& InLine);

	// The next line, by score and then by chance, but nothing heard lately. Null when no line fits at all.
	CHILLFARMGAME_API const FVillagerLine* Pick(TConstArrayView<FVillagerLine> InLines, const FVillageCast& InCast, const FVillagerMoment& InMoment,
		TConstArrayView<FVillagerHeard> InHeard, int32 InSeed);

	// Remembers that a line was said. Each line is kept once, the last one said at the end.
	CHILLFARMGAME_API void Remember(TArray<FVillagerHeard>& InOutHeard, int32 InVillager, const FVillagerLine& InLine, int32 InDay);

	// The last line a villager said, null when there is none or it no longer exists.
	CHILLFARMGAME_API const FVillagerLine* FindLast(TConstArrayView<FVillagerLine> InLines, TConstArrayView<FVillagerHeard> InHeard, int32 InVillager);

	CHILLFARMGAME_API FText Format(const FVillagerLine& InLine, const FVillageCast& InCast, const FVillagerMoment& InMoment);
}
