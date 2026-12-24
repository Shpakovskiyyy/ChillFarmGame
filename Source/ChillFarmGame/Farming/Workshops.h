#pragma once

#include "CoreMinimal.h"

#include "FarmInventory.h"

enum class EPlaceableKind : uint8;
struct FPlacedThing;


// What a workshop makes at once out of what is carried. Nothing when OutputCount is 0.
struct FWorkshopJob
{
	FItemKey Input;
	int32 InputCount = 0;
	int32 Wood = 0;
	FItemKey Output;
	int32 OutputCount = 0;
};


// What comes out of a workshop when it is emptied now.
struct FWorkshopResult
{
	FItemKey Item;
	int32 Count = 0;
	// Waiting longer makes it no better.
	bool bFinished = false;
};


// The placed things that turn goods into better ones (D55). Pure: how much and how long are the rules of each one
// (Mill, BreadOven, CiderPress, SmokeHouse, DryingRack, WineCellar, ButterChurn, CheeseAging, Loom), this only says which one applies.
//
// The mill, the oven, the press and the churn work at once. The others hold one kind of goods and work by the clock, day and
// night: FPlacedThing::Item is what went in, Waiting how many, MinutesWorked for how long, and Amount how many are
// dry on a rack.
namespace Workshops
{
	// Pieces one load holds.
	inline constexpr int32 MaxLoad = 10;

	CHILLFARMGAME_API bool WorksAtOnce(EPlaceableKind InKind);
	CHILLFARMGAME_API bool TakesTime(EPlaceableKind InKind);

	// Everything it can be given.
	CHILLFARMGAME_API TArray<FItemKey> GetInputs(EPlaceableKind InKind);

	// The most the mill, the oven, the press or the churn can make now.
	CHILLFARMGAME_API FWorkshopJob GetJob(EPlaceableKind InKind, const FFarmInventory& InCarried);

	// Rain only slows a drying rack. What has dried stays dry.
	CHILLFARMGAME_API void PassMinutes(FPlacedThing& InOutThing, int32 InMinutes, bool bInRain);

	// Of a loaded workshop that takes time. Taken too early it is what went in.
	CHILLFARMGAME_API FWorkshopResult GetResult(const FPlacedThing& InThing);

	// Clock hours until the next better result, rounded up. 0 when there is none.
	CHILLFARMGAME_API int32 GetHoursLeft(const FPlacedThing& InThing, bool bInRain);
}
