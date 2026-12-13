#include "ShopStock.h"

namespace ShopStock
{
	uint8 SeasonBit(EFarmSeason InSeason)
	{
		return static_cast<uint8>(1u << static_cast<uint8>(InSeason));
	}

	TArray<FShopItem> GetStock(TConstArrayView<FShopItem> InAll, int32 InDay)
	{
		const uint8 SeasonMask = SeasonBit(FarmCalendar::GetSeason(InDay));
		const int32 Year = FarmCalendar::GetYear(InDay);

		TArray<FShopItem> Result;
		for (const auto& Candidate : InAll)
		{
			if (Candidate.Item == NAME_None || Candidate.Price <= 0) continue;
			if ((Candidate.SeasonMask & SeasonMask) == 0) continue;
			if (Candidate.FromYear > Year) continue;
			Result.Add(Candidate);
		}
		return Result;
	}
}
