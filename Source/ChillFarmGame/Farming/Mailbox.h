#pragma once

#include "CoreMinimal.h"

// A letter waiting in a mailbox: what it is called and the day it was sent. Plain data the caller
// keeps in its own array; nothing here touches the world.
struct FMailLetter
{
	FString Id;
	int32 Day = 0;
};

// The mailbox: a plain rule over an array of letters. A letter has arrived when its day is
// today or earlier.
namespace Mailbox
{
	// Adds a letter to the end of the box. Refuses an empty id or an id already in the box.
	CHILLFARMGAME_API bool Send(TArray<FMailLetter>& InOutBox, const FString& InId, int32 InDay);

	// How many letters have arrived by InToday (day today or earlier).
	CHILLFARMGAME_API int32 CountArrived(const TArray<FMailLetter>& InBox, int32 InToday);

	// Removes the arrived letter with the lowest day (same day: the one sent first) and gives
	// its id in OutId. False, changing nothing, when no letter has arrived.
	CHILLFARMGAME_API bool TakeNext(TArray<FMailLetter>& InOutBox, int32 InToday, FString& OutId);
}
