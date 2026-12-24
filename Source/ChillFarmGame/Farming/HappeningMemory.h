#pragma once

#include "CoreMinimal.h"


// What a villager knows of a small scene in the village that is over (VillageHappenings::GetMemories).
struct CHILLFARMGAME_API FHappeningMemory
{
	FName Happening;
	FName Ending;
	int32 Theme = 0;
	// The part they had in it, INDEX_NONE when they only heard of it.
	int32 Role = INDEX_NONE;
	TArray<int32> Cast;
};

// What a line about such a scene asks for. Not set for all the other lines.
struct CHILLFARMGAME_API FHappeningTopic
{
	const TCHAR* Happening = nullptr;
	// How it ended and what it was about: any, when not set.
	const TCHAR* Ending = nullptr;
	int32 Theme = INDEX_NONE;
	// The part the speaker had in it, INDEX_NONE for somebody who only heard of it.
	int32 Role = INDEX_NONE;

	bool IsSet() const { return Happening != nullptr; }
	// The newest one that fits, null when there is none.
	const FHappeningMemory* Find(TConstArrayView<FHappeningMemory> InMemories) const;
};
