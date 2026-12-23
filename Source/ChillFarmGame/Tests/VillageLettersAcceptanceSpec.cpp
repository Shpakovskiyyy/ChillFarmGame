// Acceptance spec for QWEN-195: the examples from the task, with exactly the task's numbers.
// One test per example. No world needed: village letters are a plain rule over a mailbox array.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "VillageLetters.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FVillageLettersAcceptanceSpec, "ChillFarmGame.Farming.VillageLetters.Acceptance", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FVillageLettersAcceptanceSpec)

void FVillageLettersAcceptanceSpec::Define()
{
	It("posts the festival three days ahead once: day 10 posts, day 11 and a repeat post nothing", [this]()
	{
		TArray<FMailLetter> Box;
		TestEq(*this, TEXT("Day 10 adds one letter"), VillageLetters::Post(Box, 10), 1);
		TestEq(*this, TEXT("One letter in the box"), Box.Num(), 1);
		TestEq(*this, TEXT("Letter id"), Box[0].Id, FString(TEXT("Festival_Flower Fair_13")));
		TestEq(*this, TEXT("Letter day is the day posted"), Box[0].Day, 10);

		TestEq(*this, TEXT("Day 11 posts nothing"), VillageLetters::Post(Box, 11), 0);
		TestEq(*this, TEXT("Box unchanged"), Box.Num(), 1);

		TestEq(*this, TEXT("Posting day 10 again adds nothing"), VillageLetters::Post(Box, 10), 0);
		TestEq(*this, TEXT("Box unchanged"), Box.Num(), 1);
	});

	It("posts a birthday the day before: day 37 posts Birthday_1_38, day 39 posts Festival_Lantern Night_42", [this]()
	{
		TArray<FMailLetter> Box;
		TestEq(*this, TEXT("Day 37 adds one letter"), VillageLetters::Post(Box, 37), 1);
		TestEq(*this, TEXT("Birthday id"), Box[0].Id, FString(TEXT("Birthday_1_38")));
		TestEq(*this, TEXT("Letter day is the day posted"), Box[0].Day, 37);

		TestEq(*this, TEXT("Day 39 adds one letter"), VillageLetters::Post(Box, 39), 1);
		TestEq(*this, TEXT("Festival id"), Box[1].Id, FString(TEXT("Festival_Lantern Night_42")));
		TestEq(*this, TEXT("Letter day is the day posted"), Box[1].Day, 39);
	});

	It("posts across the year wrap: day 106 Festival_Snow Feast_109, day 112 Birthday_0_113, day 122 Festival_Flower Fair_125", [this]()
	{
		TArray<FMailLetter> Box;
		TestEq(*this, TEXT("Day 106 adds one letter"), VillageLetters::Post(Box, 106), 1);
		TestEq(*this, TEXT("Snow Feast id"), Box[0].Id, FString(TEXT("Festival_Snow Feast_109")));

		TestEq(*this, TEXT("Day 112 adds one letter"), VillageLetters::Post(Box, 112), 1);
		TestEq(*this, TEXT("Villager 0 birthday id"), Box[1].Id, FString(TEXT("Birthday_0_113")));

		TestEq(*this, TEXT("Day 122 adds one letter"), VillageLetters::Post(Box, 122), 1);
		TestEq(*this, TEXT("Flower Fair id past year 1"), Box[2].Id, FString(TEXT("Festival_Flower Fair_125")));
	});

	It("adds exactly 10 letters over the year: days 1 to 112 in order", [this]()
	{
		TArray<FMailLetter> Box;
		int32 Added = 0;
		for (int32 Day = 1; Day <= 112; ++Day) Added += VillageLetters::Post(Box, Day);
		TestEq(*this, TEXT("Letters added"), Added, 10);
		TestEq(*this, TEXT("Letters in the box"), Box.Num(), 10);
	});

	It("takes the festival letter first: after posting days 10 and 37, TakeNext on day 40", [this]()
	{
		TArray<FMailLetter> Box;
		VillageLetters::Post(Box, 10);
		VillageLetters::Post(Box, 37);

		FString Id;
		TestTrue(TEXT("A letter has arrived"), Mailbox::TakeNext(Box, 40, Id));
		TestEq(*this, TEXT("First letter"), Id, FString(TEXT("Festival_Flower Fair_13")));
		TestTrue(TEXT("The next letter has arrived too"), Mailbox::TakeNext(Box, 40, Id));
		TestEq(*this, TEXT("Second letter"), Id, FString(TEXT("Birthday_1_38")));
	});
}

#endif
