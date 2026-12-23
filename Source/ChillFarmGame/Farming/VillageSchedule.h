#pragma once

#include "CoreMinimal.h"

#include "ShopHours.h"

// Where a villager is at a given day and clock hour. Pure rules on the day number and the clock
// hour, so nothing is saved and every load gives the same answer.
namespace VillageSchedule
{
	// Where a villager is. Order matters: InSquare lists villagers by enum order.
	enum class EVillagerLocation : uint8
	{
		Home,
		Work,
		Square,
	};

	// How many villagers there are: 0 Keeper, 1 SeedSeller, 2 Blacksmith, 3 FeedSeller, 4 Weaver, 5 Gardener.
	inline constexpr int32 VillagerCount = 6;
	// The first ones keep a shop. The others work outside their own house, and go in when it rains.
	inline constexpr int32 ShopkeeperCount = 4;

	// Clock hours, 6..26 as in FarmCalendar.
	inline constexpr float HomeBeforeHour = 9.f;       // before this and from HomeFromHour: everyone is home
	inline constexpr float HomeFromHour = 20.f;
	inline constexpr float ClosedDaySquareStart = 10.f; // on the closed weekday, the square is open this long
	inline constexpr float ClosedDaySquareEnd = 16.f;
	inline constexpr float BirthdayPartyStart = 16.f;    // a birthday is spent at home until then, and in the square after it
	inline constexpr float LunchStart = 12.f;          // the one-hour lunch break, LunchStart..LunchEnd
	inline constexpr float LunchEnd = 13.f;

	// The hours every village shop keeps, the seed stall included. Closed on the third day of the week, never
	// on weekday 6: that is the sale day (ShopSale).
	CHILLFARMGAME_API FShopHours GetShopHours();

	// Where one villager is. InHours is that villager's shop (defaults to FShopHours()).
	CHILLFARMGAME_API EVillagerLocation GetPlace(int32 InVillager, int32 InDay, float InClockHour, bool bRaining, const FShopHours& InHours);

	// The villagers in the square, in enum order (villager index 0..VillagerCount-1), all using
	// default shop hours.
	CHILLFARMGAME_API TArray<int32> InSquare(int32 InDay, float InClockHour, bool bRaining);
}
