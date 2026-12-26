#pragma once

#include "CoreMinimal.h"

#include "VillageLayout.h"


// What somebody in a village does for a living.
struct CHILLFARMGAME_API FVillagerJob
{
	FText Name;

	// Where they work. Unset, or where the village has no such building, it is outside their own house.
	TOptional<EVillageBuildingKind> Workplace;
	// Which building of that kind, and their place before it when others work there too.
	int32 Building = 0;
	int32 Place = 0;

	// Others come here to buy something, so somebody always minds it.
	bool bShop = false;
	// Goes on until everyone goes home.
	bool bEvenings = false;

	// Something from their work, for the journal (JournalIcons).
	FName Picture;
	FLinearColor Color = FLinearColor::White;

	// Ids of crops and items.
	TArray<FName> Loved;
	TArray<FName> Liked;
	TArray<FName> Disliked;
};


// The jobs in villager order, the same in every world. A village has the first VillageSchedule::VillagerCount of them,
// a town has all. New ones go at the end: a save knows villagers by their number.
namespace VillageJobs
{
	inline constexpr int32 Innkeeper = 6;

	// An unknown villager counts as the gardener.
	CHILLFARMGAME_API const FVillagerJob& Get(int32 InVillager);

	// How many work where this villager does, themselves included.
	CHILLFARMGAME_API int32 CountWorkers(int32 InVillager);
}
