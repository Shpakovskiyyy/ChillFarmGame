#pragma once

#include "CoreMinimal.h"

#include "FarmCalendar.h"
#include "JournalIcons.h"
#include "VillageSchedule.h"

class UFarmerComponent;
struct FDayWeather;
struct FVillageLife;


enum class EJournalPage : uint8 { Backpack, Calendar, Village, FarmBook, Map };


struct FJournalItem
{
	FJournalIcon Icon;
	FText Name;
	// Empty for a single one.
	FString Count;
	// Only for harvested crops.
	FText Quality;
	// Money for one; 0 cannot be sold.
	int32 Price = 0;
	FString Weight;
};

struct FJournalBackpack
{
	TArray<FJournalItem> Items;
	// "38.4 kg of 100.0 kg" and how much of the bar is filled.
	FString Load;
	float LoadShare = 0.f;
	FString LoadPercent;
	FString Money;
};


struct FJournalDay
{
	bool bToday = false;
	bool bPast = false;
	bool bFestival = false;
	bool bBirthday = false;
};

// A drawing with a title and a line under it.
struct FJournalNote
{
	FName Picture;
	FText Title;
	FText Line;
	// Set for the moon: its phase, drawn as a shadow over the full moon.
	TOptional<float> MoonPhase;
};

struct FJournalCalendar
{
	FText Title;
	// One per day of the season.
	TArray<FJournalDay> Days;
	TArray<FJournalNote> Notes;
};


struct FJournalFriend
{
	// Something from their work.
	FName Picture;
	FText Name;
	FText Job;
	int32 Hearts = 0;
	FText Talked;
};

// Something asked for: a part of the basket or an order.
struct FJournalWish
{
	FJournalIcon Icon;
	FText Name;
	FString Progress;
	bool bDone = false;
	// Orders only.
	int32 Reward = 0;
	FString Due;
};

struct FJournalVillage
{
	TArray<FJournalFriend> Friends;
	FText BasketName;
	bool bBasketDone = false;
	TArray<FJournalWish> Basket;
	TArray<FJournalWish> Orders;
};


struct FJournalBar
{
	FString Day;
	int32 Money = 0;
	// "1.2k", empty without income.
	FString Label;
	bool bToday = false;
};

struct FJournalFarmBook
{
	TArray<FJournalBar> Week;
	FString Today;
	FString Savings;
	FString Debt;
	FText Tax;
	TArray<FJournalNote> Catches;
	TArray<FJournalNote> Tools;
};


// What the journal's pages say, read from the game's state when a page is opened. No drawing, and nothing changes.
namespace JournalPages
{
	inline constexpr int32 NumPages = 5;
	inline constexpr int32 DaysPerWeek = 7;

	CHILLFARMGAME_API FText GetTitle(EJournalPage InPage);
	// The page so many tabs on, round the ends.
	CHILLFARMGAME_API EJournalPage Step(EJournalPage InPage, int32 InSteps);

	CHILLFARMGAME_API FJournalBackpack MakeBackpack(const UFarmerComponent& InFarmer);

	// The weather is left out when the world has none yet.
	struct FCalendarWeather
	{
		const FDayWeather& Today;
		const FDayWeather& Tomorrow;
		int32 Celsius = 0;
	};
	// With the birthdays of the first InResidents villagers.
	CHILLFARMGAME_API FJournalCalendar MakeCalendar(int32 InDay, float InTimeOfDay01, const FCalendarWeather* InWeather,
		int32 InResidents = VillageSchedule::VillagerCount);

	CHILLFARMGAME_API FJournalVillage MakeVillage(const FVillageLife& InLife, int32 InSeed, int32 InDay);

	// InBinValue is what waits in the shipping bin: tonight's income, which the ledger only gets overnight.
	CHILLFARMGAME_API FJournalFarmBook MakeFarmBook(const UFarmerComponent& InFarmer, int32 InDay, int32 InBinValue);

	// "Village, 320 m north-east", from tile to tile. Just the name when they are the same.
	CHILLFARMGAME_API FText DescribeWay(const FText& InName, const FIntPoint& InFrom, const FIntPoint& InTo, float InTileSize);
}
