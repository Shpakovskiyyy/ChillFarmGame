// When a village shop is open.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "ShopHours.h"

using namespace TileTestUtils;

namespace ShopHoursSpecPrivate
{
	// The default hours: open 9..17, closed on weekday 6.
	FShopHours MakeDefaultHours()
	{
		return FShopHours{};
	}
}

using namespace ShopHoursSpecPrivate;

BEGIN_DEFINE_SPEC(FShopHoursSpec, "ChillFarmGame.Farming.ShopHours", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FShopHoursSpec)

void FShopHoursSpec::Define()
{
	Describe("GetWeekday", [this]()
	{
		It("makes day 1 weekday 0 and repeats every 7 days", [this]()
		{
			TestEq(*this, TEXT("Day 1"), ShopHours::GetWeekday(1), 0);
			TestEq(*this, TEXT("Day 7"), ShopHours::GetWeekday(7), 6);
			TestEq(*this, TEXT("Day 8"), ShopHours::GetWeekday(8), 0);
		});
	});

	Describe("IsOpen", [this]()
	{
		It("opens at Open and closes at Close", [this]()
		{
			const auto Hours = MakeDefaultHours();
			TestTrue(TEXT("At 9.0 on day 1"), ShopHours::IsOpen(1, 9.0f, Hours));
			TestFalse(TEXT("At 8.9 on day 1"), ShopHours::IsOpen(1, 8.9f, Hours));
			TestTrue(TEXT("At 16.9 on day 1"), ShopHours::IsOpen(1, 16.9f, Hours));
			TestFalse(TEXT("At 17.0 on day 1"), ShopHours::IsOpen(1, 17.0f, Hours));
		});

		It("is closed on the closed weekday, and open with ClosedWeekday -1", [this]()
		{
			const auto Closed = MakeDefaultHours();
			TestFalse(TEXT("Day 7 at 12"), ShopHours::IsOpen(7, 12.0f, Closed));

			auto NeverClosed = MakeDefaultHours();
			NeverClosed.ClosedWeekday = -1;
			TestTrue(TEXT("Day 7 at 12, never closed"), ShopHours::IsOpen(7, 12.0f, NeverClosed));
		});
	});

	Describe("NextOpenDay", [this]()
	{
		It("is the first day after InDay that is not the closed weekday", [this]()
		{
			const auto Hours = MakeDefaultHours();
			TestEq(*this, TEXT("After day 6"), ShopHours::NextOpenDay(6, Hours), 8);
			TestEq(*this, TEXT("After day 7"), ShopHours::NextOpenDay(7, Hours), 8);
			TestEq(*this, TEXT("After day 1"), ShopHours::NextOpenDay(1, Hours), 2);
		});
	});
}

#endif
