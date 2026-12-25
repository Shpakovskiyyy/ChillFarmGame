#pragma once

#include "CoreMinimal.h"

#include "VillagerTalk.h"


// Something two villagers say to each other, or one calls out to the farmer when there is no reply.
// What is not set does not matter; what is set has to be true.
//
// Both texts may use {Me} (who begins), {Other} (who replies), {Third} (somebody else), {Festival}, {Days}, {Birthday}
// and {Crop}. With a deed, {About} is whom the farmer did it for and {Thing} is what they got.
struct CHILLFARMGAME_API FVillageChatLine
{
	const TCHAR* Id = TEXT("");
	FText Text;
	FText Reply;

	TOptional<EVillagerTie> Tie;
	TOptional<EVillagerTrait> Trait;
	TOptional<EVillagerTrait> ReplyTrait;
	TOptional<EVillagerPast> Past;
	TOptional<EVillagerWant> Want;
	TOptional<EVillagerSky> Sky;
	TOptional<EFarmSeason> Season;
	TOptional<EVillagerEvent> Event;
	// Something the farmer did for a third villager, or for the one who begins when bOwnDeed is set. For the whole
	// village it is always the first.
	TOptional<EVillageDeed> Deed;
	bool bOwnDeed = false;
	// A small scene in the village that is over, which neither of the two played in. {First} and {Second} did.
	FHappeningTopic Topic;
	// For calls to the farmer.
	int32 MinHearts = 0;

	bool IsCall() const { return Reply.IsEmpty(); }
};

// What villagers say when nobody has asked them. Pure rules. Nothing is saved, and it does not count as a talk
// (VillagerTalk::Remember): the farmer only overhears it.
namespace VillageChat
{
	// All lines there are (VillageChatLines.cpp).
	CHILLFARMGAME_API TConstArrayView<FVillageChatLine> GetLines();

	// InMoment is that of the one who begins. InOther is INDEX_NONE for a call to the farmer.
	CHILLFARMGAME_API bool Fits(const FVillageChatLine& InLine, const FVillageCast& InCast, const FVillagerMoment& InMoment, int32 InOther);

	// A line by chance, the fitting ones that ask for more being likelier. Not one of InRecent, the newest last, unless
	// nothing else is left. A third of the lines has its turn each day, so two days in a row sound different even
	// after a reload. What is about an event or a deed can always be said. Null when nothing fits.
	CHILLFARMGAME_API const FVillageChatLine* Pick(TConstArrayView<FVillageChatLine> InLines, const FVillageCast& InCast, const FVillagerMoment& InMoment,
		int32 InOther, TConstArrayView<FName> InRecent, int32 InSeed);

	CHILLFARMGAME_API FText Format(const FText& InText, const FVillageChatLine& InLine, const FVillageCast& InCast, const FVillagerMoment& InMoment, int32 InOther);

	// Long enough to read.
	CHILLFARMGAME_API float GetSeconds(const FText& InText);

	// Friends have more to say to each other than others: how many exchanges one meeting has.
	CHILLFARMGAME_API int32 GetExchanges(EVillagerTie InTie);
}
