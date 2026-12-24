#include "MarketDay.h"

#include "AuctionBid.h"
#include "CraftBook.h"
#include "GemRocks.h"


namespace MarketDay
{
	namespace
	{
		constexpr uint32 LotSalt = 0x4C4F5453;
		constexpr uint32 RivalSalt = 0x52495641;

		uint32 Roll(int32 InSeed, int32 InDay, uint32 InSalt)
		{
			return MurmurFinalize32(HashCombineFast(MurmurFinalize32(static_cast<uint32>(InSeed) ^ InSalt), static_cast<uint32>(InDay)));
		}

		int32 GetCurrent(const FSavedMarket& InMarket, int32 InDay, int32 InWorth)
		{
			constexpr int64 Percent = 100;
			if (InMarket.AuctionDay == InDay) return InMarket.CurrentBid;
			return static_cast<int32>(FMath::Max(0, InWorth) * static_cast<int64>(OpeningPercent) / Percent);
		}
	}

	FAuctionLot GetLot(int32 InSeed, int32 InDay)
	{
		// Mostly things that save work: for repairs, upgrades and the workbench.
		static const FAuctionLot Lots[] = {
			{ UCraftBook::WoodId, 40 }, { UCraftBook::StoneId, 30 }, { UCraftBook::ClayId, 20 }, { UCraftBook::ClothId, 3 },
			{ UCraftBook::FlourId, 8 }, { GemRocks::GetItemId(2), 1 }, { GemRocks::GetItemId(3), 1 },
		};
		return Lots[Roll(InSeed, InDay, LotSalt) % UE_ARRAY_COUNT(Lots)];
	}

	int32 GetRivalLimit(int32 InSeed, int32 InDay, int32 InWorth)
	{
		constexpr int64 Percent = 100;
		const int32 Share = MinLimitPercent + static_cast<int32>(Roll(InSeed, InDay, RivalSalt) % (MaxLimitPercent - MinLimitPercent + 1));
		return static_cast<int32>(FMath::Max(0, InWorth) * static_cast<int64>(Share) / Percent);
	}

	void Rent(FSavedMarket& InOutMarket, int32 InDay, int32 InDays)
	{
		InOutMarket.RentedUntil = FMath::Max(InOutMarket.RentedUntil, InDay - 1) + FMath::Max(0, InDays);
	}

	bool IsSold(const FSavedMarket& InMarket, int32 InDay)
	{
		return InMarket.AuctionDay == InDay && InMarket.bSold;
	}

	int32 GetNextBid(const FSavedMarket& InMarket, int32 InDay, int32 InWorth)
	{
		return AuctionBid::NextBid(GetCurrent(InMarket, InDay, InWorth));
	}

	bool Bid(FSavedMarket& InOutMarket, int32 InDay, int32 InWorth, int32 InRivalLimit)
	{
		if (IsSold(InOutMarket, InDay)) return false;

		const int32 Offer = GetNextBid(InOutMarket, InDay, InWorth);
		InOutMarket.AuctionDay = InDay;
		// Last week's lot may have been sold.
		InOutMarket.bSold = false;
		// The other bidder answers every offer below their limit, and never goes over it.
		if (Offer < InRivalLimit)
		{
			InOutMarket.CurrentBid = FMath::Min(AuctionBid::NextBid(Offer), InRivalLimit);
			return false;
		}
		InOutMarket.CurrentBid = Offer;
		InOutMarket.bSold = true;
		return true;
	}
}
