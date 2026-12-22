#pragma once

#include "CoreMinimal.h"

// The fixed table of processing recipes: an input item to an output item, with minutes per batch.
// Recipe and item names are the data itself; the counts around a start are the named constants
// below. A recipe table is closed for now: Start refuses a name that is not in it.
namespace StationRecipes
{
	// The most batches one Start takes.
	inline constexpr int32 MaxBatchesPerStart = 5;

	// The stations in the bank, valid ids 0..BankStationCount-1.
	inline constexpr int32 BankStationCount = 4;

	// One recipe: an input item to an output item, with a minutes-per-batch cost.
	struct FStationRecipe
	{
		FName Recipe = NAME_None;
		FName Input = NAME_None;
		int32 InputPerBatch = 0;
		FName Output = NAME_None;
		int32 OutputPerBatch = 0;
		int32 MinutesPerBatch = 0;
	};

	// The recipe under its name, or nullptr when unknown (Start refuses it).
	CHILLFARMGAME_API const FStationRecipe* Find(const FName& InRecipe);
}
