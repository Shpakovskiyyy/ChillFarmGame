#pragma once

#include "CoreMinimal.h"

#include "FarmInventory.h"

enum class EWeatherType : uint8;


// The picture of one item: its own, or a seed bag or a jar with the crop small on top.
struct FJournalIcon
{
	FName Picture;
	// None for most items.
	FName Badge;
};


// Which drawing stands for what in the journal. A name is a texture T_<name> in the journal's content folder
// (make_journal_assets.py imports them). Pure names, nothing is loaded here.
namespace JournalIcons
{
	inline const FName Coin = TEXT("Coin");
	inline const FName Festival = TEXT("Festival");
	inline const FName Birthday = TEXT("Birthday");
	inline const FName Compass = TEXT("Compass");
	inline const FName Moon = TEXT("Moon");
	inline const FName Notebook = TEXT("Notebook");

	CHILLFARMGAME_API FJournalIcon Get(const FItemKey& InItem);
	CHILLFARMGAME_API FName GetWeather(EWeatherType InType);
	// Something from a villager's work, by villager index. It stands for them until they have models to take portraits of.
	// None for anyone else.
	CHILLFARMGAME_API FName GetWork(int32 InVillager);

	// Every picture there is a drawing of, the notebook included.
	CHILLFARMGAME_API const TArray<FName>& GetAll();
}
