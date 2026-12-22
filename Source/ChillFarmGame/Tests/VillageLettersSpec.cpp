// Rules spec for the village letters: the morning rule over a mailbox array.
// No world needed: the rule reads the festival and birthday calendars through their namespaces.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "VillageLetters.h"

using namespace TileTestUtils;

namespace VillageLettersSpecPrivate
{
	// Ids the rules build, spelled out so a test is not just the rule run again.
	const FString FlowerFairDay13Id = FString(TEXT("Festival_Flower Fair_13"));
	const FString Villager0Day113Id = FString(TEXT("Birthday_0_113"));
	const FString Villager1Day38Id = FString(TEXT("Birthday_1_38"));
	const FString Villager2Day75Id = FString(TEXT("Birthday_2_75"));
}

BEGIN_DEFINE_SPEC(FVillageLettersSpec, "ChillFarmGame.Farming.VillageLetters", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FVillageLettersSpec)

void FVillageLettersSpec::Define()
{
	using namespace VillageLettersSpecPrivate;

	It("posts nothing on a day below 1, however the rule would clamp it", [this]()
	{
		TArray<FMailLetter> Box;
		TestEq(*this, TEXT("Day 0 posts nothing"), VillageLetters::Post(Box, 0), 0);
		TestEq(*this, TEXT("Day -5 posts nothing"), VillageLetters::Post(Box, -5), 0);
		TestEq(*this, TEXT("Box stays empty"), Box.Num(), 0);
	});

	It("announces a festival only on the day exactly FestivalReminderDays ahead", [this]()
	{
		TArray<FMailLetter> Box;
		TestEq(*this, TEXT("The eve posts nothing"), VillageLetters::Post(Box, 12), 0);
		TestEq(*this, TEXT("Three days ahead posts the festival"), VillageLetters::Post(Box, 10), 1);
		TestEq(*this, TEXT("Festival id"), Box[0].Id, FlowerFairDay13Id);
		TestEq(*this, TEXT("The letter's day is the day posted"), Box[0].Day, 10);
		TestEq(*this, TEXT("The next day posts nothing"), VillageLetters::Post(Box, 11), 0);
	});

	It("posts each villager's birthday the day before", [this]()
	{
		// Villager days of the year: 0 -> 1, 1 -> 38, 2 -> 75.
		TArray<FMailLetter> Box;
		TestEq(*this, TEXT("Day 0 would need tomorrow day 1"), VillageLetters::Post(Box, 0), 0);
		TestEq(*this, TEXT("Day 1 has no letter: villager 0's day 1 is not announced"), VillageLetters::Post(Box, 1), 0);
		TestEq(*this, TEXT("Day 37 posts villager 1"), VillageLetters::Post(Box, 37), 1);
		TestEq(*this, TEXT("Villager 1 id"), Box[0].Id, Villager1Day38Id);
		TestEq(*this, TEXT("Day 74 posts villager 2"), VillageLetters::Post(Box, 74), 1);
		TestEq(*this, TEXT("Villager 2 id"), Box[1].Id, Villager2Day75Id);
	});

	It("keeps the absolute birthday in the id across the year boundary", [this]()
	{
		TArray<FMailLetter> Box;
		TestEq(*this, TEXT("Day 112 posts one letter"), VillageLetters::Post(Box, 112), 1);
		TestEq(*this, TEXT("Absolute day past the year"), Box[0].Id, Villager0Day113Id);
		TestEq(*this, TEXT("Letter day is the day posted"), Box[0].Day, 112);
	});

	It("posts one festival letter even when the year wraps around it", [this]()
	{
		// Day 109 is Snow Feast. Day 110 is too early to announce the next Flower Fair.
		TArray<FMailLetter> Box;
		TestEq(*this, TEXT("Day 106 announces Snow Feast"), VillageLetters::Post(Box, 106), 1);
		TestEq(*this, TEXT("Snow Feast id, absolute day"), Box[0].Id, FString(TEXT("Festival_Snow Feast_109")));
		TestEq(*this, TEXT("Day 110 posts nothing"), VillageLetters::Post(Box, 110), 0);
		TestEq(*this, TEXT("Box unchanged"), Box.Num(), 1);
	});
}

#endif
