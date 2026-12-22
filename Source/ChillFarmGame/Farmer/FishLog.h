#pragma once

#include "CoreMinimal.h"
#include "UObject/SoftObjectPath.h"

#include "FishLog.generated.h"


// What the farmer has caught of one fish.
USTRUCT()
struct FFishLogEntry
{
	GENERATED_BODY()

	UPROPERTY()
	FSoftObjectPath Fish;

	UPROPERTY()
	int32 Count = 0;

	UPROPERTY()
	int32 BiggestCm = 0;
};


// Every fish the farmer has caught, one entry per kind. Plain data; the save stores it as it is.
USTRUCT()
struct CHILLFARMGAME_API FFishLog
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FFishLogEntry> Entries;

	// Notes a catch. Returns whether it is the biggest of its kind, which the first one always is.
	bool Add(const FSoftObjectPath& InFish, int32 InCm);

	const FFishLogEntry* Find(const FSoftObjectPath& InFish) const;
};
