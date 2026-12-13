// Which day of the year a villager celebrates a birthday.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Birthdays.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FBirthdaysSpec, "ChillFarmGame.Farming.Birthdays", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FBirthdaysSpec)

void FBirthdaysSpec::Define()
{
	Describe("GetDayOfYear", [this]()
	{
		It("gives the birthday days of the first villagers", [this]()
		{
			TestEq(*this, TEXT("Villager 0"), Birthdays::GetDayOfYear(0), 1);
			TestEq(*this, TEXT("Villager 1"), Birthdays::GetDayOfYear(1), 38);
			TestEq(*this, TEXT("Villager 2"), Birthdays::GetDayOfYear(2), 75);
			TestEq(*this, TEXT("Villager 3"), Birthdays::GetDayOfYear(3), 112);
			TestEq(*this, TEXT("Villager 4"), Birthdays::GetDayOfYear(4), 37);
		});

		It("gives 0 for a negative villager", [this]()
		{
			TestEq(*this, TEXT("Villager -1"), Birthdays::GetDayOfYear(-1), 0);
		});

		It("always lands inside the year", [this]()
		{
			for (int32 Villager = 0; Villager < 200; ++Villager)
			{
				const auto Day = Birthdays::GetDayOfYear(Villager);
				TestTrue(FString::Printf(TEXT("Villager %d has day %d"), Villager, Day), Day >= 1 && Day <= Birthdays::DaysPerYear);
			}
		});
	});

	Describe("IsBirthday", [this]()
	{
		It("is true on the villager's day", [this]()
		{
			TestTrue(TEXT("Villager 0 on day 1"), Birthdays::IsBirthday(0, 1));
			TestTrue(TEXT("Villager 0 wraps to day 113"), Birthdays::IsBirthday(0, 113));
			TestTrue(TEXT("Villager 1 on day 38"), Birthdays::IsBirthday(1, 38));
		});

		It("is false on any other day", [this]()
		{
			TestFalse(TEXT("Villager 1 on day 37"), Birthdays::IsBirthday(1, 37));
			TestFalse(TEXT("Negative villager"), Birthdays::IsBirthday(-1, 1));
			TestFalse(TEXT("Day 0"), Birthdays::IsBirthday(0, 0));
		});
	});
}

#endif
