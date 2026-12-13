// Which items a shop sells today.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "ShopStock.h"

using namespace TileTestUtils;

namespace ShopStockSpecPrivate
{
	FShopItem MakeItem(const TCHAR* InName, uint8 InSeasonMask, int32 InPrice, int32 InFromYear)
	{
		FShopItem Result;
		Result.Item = InName;
		Result.SeasonMask = InSeasonMask;
		Result.Price = InPrice;
		Result.FromYear = InFromYear;
		return Result;
	}

	// A all year 10; B spring only 5; C winter only 7; D spring from year 2, 9; E price 0.
	TArray<FShopItem> ExampleItems()
	{
		return {
			MakeItem(TEXT("A"), 0x0F, 10, 1),
			MakeItem(TEXT("B"), ShopStock::SeasonBit(EFarmSeason::Spring), 5, 1),
			MakeItem(TEXT("C"), ShopStock::SeasonBit(EFarmSeason::Winter), 7, 1),
			MakeItem(TEXT("D"), ShopStock::SeasonBit(EFarmSeason::Spring), 9, 2),
			MakeItem(TEXT("E"), 0x0F, 0, 1),
			MakeItem(TEXT(""), 0x0F, 10, 1),
			MakeItem(TEXT("F"), 0x0F, -1, 1),
		};
	}

	// The stock's item names joined with commas, readable in failures.
	FString NamesOf(const TArray<FShopItem>& InItems)
	{
		FString Result;
		for (const auto& Item : InItems)
		{
			if (!Result.IsEmpty()) Result += TEXT(",");
			Result += Item.Item.ToString();
		}
		return Result;
	}
}

using namespace ShopStockSpecPrivate;

BEGIN_DEFINE_SPEC(FShopStockSpec, "ChillFarmGame.Farming.ShopStock", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FShopStockSpec)

void FShopStockSpec::Define()
{
	Describe("SeasonBit", [this]()
	{
		It("is 1 << the season index", [this]()
		{
			TestEq(*this, TEXT("Spring"), ShopStock::SeasonBit(EFarmSeason::Spring), static_cast<uint8>(1));
			TestEq(*this, TEXT("Summer"), ShopStock::SeasonBit(EFarmSeason::Summer), static_cast<uint8>(2));
			TestEq(*this, TEXT("Autumn"), ShopStock::SeasonBit(EFarmSeason::Autumn), static_cast<uint8>(4));
			TestEq(*this, TEXT("Winter"), ShopStock::SeasonBit(EFarmSeason::Winter), static_cast<uint8>(8));
		});
	});

	Describe("GetStock", [this]()
	{
		It("keeps only the items today's season and year allow, in order", [this]()
		{
			TestEq(*this, TEXT("Day 1, spring year 1"), NamesOf(ShopStock::GetStock(ExampleItems(), 1)), FString(TEXT("A,B")));
			TestEq(*this, TEXT("Day 85, winter year 1"), NamesOf(ShopStock::GetStock(ExampleItems(), 85)), FString(TEXT("A,C")));
			TestEq(*this, TEXT("Day 113, spring year 2"), NamesOf(ShopStock::GetStock(ExampleItems(), 113)), FString(TEXT("A,B,D")));
		});

		It("keeps nothing else: no name, no price, empty list", [this]()
		{
			const TArray<FShopItem> Empty;
			TestEq(*this, TEXT("Empty list"), ShopStock::GetStock(Empty, 1).Num(), 0);
		});
	});
}

#endif
