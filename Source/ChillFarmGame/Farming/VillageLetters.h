#pragma once

#include "CoreMinimal.h"
#include "Mailbox.h"
#include "VillageSchedule.h"

// Village letters: a plain rule over a mailbox array. Like the festivals and birthdays it reads,
// a morning's letters are decided by the day number alone, so nothing is saved.
namespace VillageLetters
{
	// How far ahead a festival is announced.
	inline constexpr int32 FestivalReminderDays = 3;
	// The villagers who write letters: ids 0 .. VillagerCount - 1.
	inline constexpr int32 VillagerCount = VillageSchedule::VillagerCount;

	// Posts the morning letters for InDay into the box: the festival reminder when a festival
	// is exactly FestivalReminderDays ahead, then each villager's birthday letter for tomorrow,
	// in villager order. Returns how many letters were added. A day below 1 posts nothing.
	CHILLFARMGAME_API int32 Post(TArray<FMailLetter>& InOutBox, int32 InDay);
}
