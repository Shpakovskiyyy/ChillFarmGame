#include "Workshops.h"

#include "BreadOven.h"
#include "ButterChurn.h"
#include "CheeseAging.h"
#include "CiderPress.h"
#include "CraftBook.h"
#include "CropBook.h"
#include "CropType.h"
#include "DryingRack.h"
#include "FarmItems.h"
#include "FishType.h"
#include "Loom.h"
#include "Mill.h"
#include "PlaceableRules.h"
#include "PlaceableType.h"
#include "SmokeHouse.h"
#include "WineCellar.h"


namespace WorkshopsPrivate
{
	constexpr int32 MinutesPerHour = 60;
	constexpr int32 MinutesPerDay = 24 * MinutesPerHour;
	constexpr int32 MaxCellarSteps = WineCellar::MaxBonusPercent / WineCellar::PercentPerStep;
	// Longer than anything takes, so the count cannot run away in an old cask.
	constexpr int32 MaxMinutes = 365 * MinutesPerDay;

	const UItemType* FindGoods(FName InId)
	{
		return UCraftBook::Get().FindItem(InId);
	}

	void AddGoods(const UItemType* InItem, TArray<FItemKey>& OutInputs)
	{
		if (InItem) OutInputs.Add(FItemKey::OfGoods(InItem));
	}

	int32 GetCellarSteps(int32 InMinutes)
	{
		return FMath::Clamp(InMinutes / (WineCellar::DaysPerStep * MinutesPerDay), 0, MaxCellarSteps);
	}

	int32 GetHoursUntil(int32 InMinutes, int32 InHours)
	{
		return FMath::Max(0, FMath::DivideAndRoundUp(InHours * MinutesPerHour - InMinutes, MinutesPerHour));
	}
}


namespace Workshops
{
	bool WorksAtOnce(EPlaceableKind InKind)
	{
		return InKind == EPlaceableKind::Mill || InKind == EPlaceableKind::BreadOven || InKind == EPlaceableKind::CiderPress || InKind == EPlaceableKind::ButterChurn;
	}

	bool TakesTime(EPlaceableKind InKind)
	{
		return InKind == EPlaceableKind::SmokeHouse || InKind == EPlaceableKind::DryingRack || InKind == EPlaceableKind::CiderCask || InKind == EPlaceableKind::CheeseShelf
			|| InKind == EPlaceableKind::Loom;
	}

	TArray<FItemKey> GetInputs(EPlaceableKind InKind)
	{
		using namespace WorkshopsPrivate;

		TArray<FItemKey> Inputs;
		switch (InKind)
		{
			case EPlaceableKind::Mill:
				for (const UCropType* Crop : UCropBook::Get().Crops) if (Crop && Crop->bGrain) Inputs.Add(FItemKey::OfCrop(EItemKind::Produce, Crop));
				break;
			case EPlaceableKind::BreadOven:
				AddGoods(FindGoods(UCraftBook::FlourId), Inputs);
				break;
			case EPlaceableKind::CiderPress:
				AddGoods(FindGoods(UCraftBook::AppleId), Inputs);
				break;
			case EPlaceableKind::SmokeHouse:
			{
				TArray<const UItemType*> Raw = { FindGoods(UCraftBook::CrabId) };
				for (const auto* Fish : FarmItems::GetFish()) Raw.Add(Fish);
				for (const auto* Item : Raw)
				{
					// A fish without its smoked goods in the book cannot be smoked.
					if (Item && FindGoods(UCraftBook::GetSmokedId(Item->GetItemId(), 1)) && FindGoods(UCraftBook::GetSmokedId(Item->GetItemId(), 2))) AddGoods(Item, Inputs);
				}
				break;
			}
			case EPlaceableKind::DryingRack:
				for (const auto& Id : { UCraftBook::HerbsId, UCraftBook::MushroomId }) if (FindGoods(UCraftBook::GetDriedId(Id))) AddGoods(FindGoods(Id), Inputs);
				break;
			case EPlaceableKind::CiderCask:
				AddGoods(FindGoods(UCraftBook::GetCiderId(0)), Inputs);
				break;
			case EPlaceableKind::ButterChurn:
			case EPlaceableKind::CheeseShelf:
				AddGoods(FindGoods(UCraftBook::MilkId), Inputs);
				break;
			case EPlaceableKind::Loom:
				AddGoods(FindGoods(UCraftBook::WoolId), Inputs);
				break;
			default:
				break;
		}
		return Inputs;
	}

	FWorkshopJob GetJob(EPlaceableKind InKind, const FFarmInventory& InCarried)
	{
		using namespace WorkshopsPrivate;

		FWorkshopJob Job;
		if (!WorksAtOnce(InKind)) return Job;
		const auto Inputs = GetInputs(InKind);
		if (Inputs.IsEmpty()) return Job;

		Job.Input = Inputs[0];
		if (InKind == EPlaceableKind::Mill)
		{
			// The grain there is most of.
			auto CountOf = [&InCarried](const FItemKey& InGrain) { return InCarried.Count(EItemKind::Produce, InGrain.Crop); };
			for (const auto& Grain : Inputs) if (CountOf(Grain) > CountOf(Job.Input)) Job.Input = Grain;

			const int32 Carried = CountOf(Job.Input);
			const auto Ground = Mill::Grind(Carried);
			Job.Output = FItemKey::OfGoods(FindGoods(UCraftBook::FlourId));
			Job.OutputCount = Ground.Flour;
			Job.InputCount = Carried - Ground.Leftover;
		}
		else if (InKind == EPlaceableKind::BreadOven)
		{
			const int32 Wood = InCarried.Count(FItemKey::OfGoods(FindGoods(UCraftBook::WoodId)));
			Job.Output = FItemKey::OfGoods(FindGoods(UCraftBook::BreadId));
			Job.OutputCount = BreadOven::Loaves(InCarried.Count(Job.Input), Wood);
			Job.InputCount = Job.OutputCount * BreadOven::FlourPerLoaf;
			Job.Wood = Job.OutputCount * BreadOven::WoodPerLoaf;
		}
		else if (InKind == EPlaceableKind::ButterChurn)
		{
			const int32 Carried = InCarried.Count(Job.Input);
			Job.Output = FItemKey::OfGoods(FindGoods(UCraftBook::ButterId));
			Job.OutputCount = ButterChurn::Butter(Carried);
			Job.InputCount = Carried - ButterChurn::Leftover(Carried);
		}
		else
		{
			const int32 Carried = InCarried.Count(Job.Input);
			Job.Output = FItemKey::OfGoods(FindGoods(UCraftBook::GetCiderId(0)));
			Job.OutputCount = CiderPress::Bottles(Carried);
			Job.InputCount = Carried - CiderPress::ApplesLeft(Carried);
		}
		if (!Job.Output.IsValid()) Job.OutputCount = 0;
		return Job;
	}

	void PassMinutes(FPlacedThing& InOutThing, int32 InMinutes, bool bInRain)
	{
		using namespace WorkshopsPrivate;

		if (!InOutThing.Type || !TakesTime(InOutThing.Type->Kind) || !InOutThing.Item || InOutThing.Waiting < 1) return;
		InOutThing.MinutesWorked = FMath::Min(InOutThing.MinutesWorked + FMath::Max(0, InMinutes), MaxMinutes);
		if (InOutThing.Type->Kind == EPlaceableKind::DryingRack && DryingRack::IsDry(InOutThing.MinutesWorked / MinutesPerHour, bInRain)) InOutThing.Amount = InOutThing.Waiting;
	}

	FWorkshopResult GetResult(const FPlacedThing& InThing)
	{
		using namespace WorkshopsPrivate;

		FWorkshopResult Result;
		if (!InThing.Type || !TakesTime(InThing.Type->Kind) || !InThing.Item || InThing.Waiting < 1) return Result;

		const auto RawId = InThing.Item->GetItemId();
		const int32 Hours = InThing.MinutesWorked / MinutesPerHour;
		FName Id;
		switch (InThing.Type->Kind)
		{
			case EPlaceableKind::SmokeHouse:
				Result.bFinished = Hours >= SmokeHouse::DoubleBonusHours;
				if (Hours >= SmokeHouse::HalfBonusHours) Id = UCraftBook::GetSmokedId(RawId, Result.bFinished ? 2 : 1);
				break;
			case EPlaceableKind::DryingRack:
				Result.bFinished = InThing.Amount > 0;
				if (Result.bFinished) Id = UCraftBook::GetDriedId(RawId);
				break;
			case EPlaceableKind::CheeseShelf:
			{
				const int32 Grade = CheeseAging::Grade(Hours / 24);
				Result.bFinished = Grade >= CheeseAging::NumGradeFirstDays;
				if (Grade > 0) Id = UCraftBook::GetCheeseId(Grade);
				break;
			}
			case EPlaceableKind::Loom:
				// The whole load or nothing, so a result is always one kind of goods.
				Result.bFinished = Loom::Ready(InThing.Waiting, Hours) >= InThing.Waiting;
				if (Result.bFinished) Id = UCraftBook::ClothId;
				break;
			default:
			{
				const int32 Steps = GetCellarSteps(InThing.MinutesWorked);
				Result.bFinished = Steps >= MaxCellarSteps;
				if (Steps > 0) Id = UCraftBook::GetCiderId(Steps);
				break;
			}
		}

		const auto* Made = Id.IsNone() ? nullptr : FindGoods(Id);
		Result.Item = FItemKey::OfGoods(Made ? Made : InThing.Item.Get());
		Result.Count = InThing.Waiting;
		return Result;
	}

	int32 GetHoursLeft(const FPlacedThing& InThing, bool bInRain)
	{
		using namespace WorkshopsPrivate;

		const auto Now = GetResult(InThing);
		if (Now.Count < 1 || Now.bFinished) return 0;
		const int32 Minutes = InThing.MinutesWorked;
		switch (InThing.Type->Kind)
		{
			case EPlaceableKind::SmokeHouse:
				return GetHoursUntil(Minutes, Minutes < SmokeHouse::HalfBonusHours * MinutesPerHour ? SmokeHouse::HalfBonusHours : SmokeHouse::DoubleBonusHours);
			case EPlaceableKind::DryingRack:
				return GetHoursUntil(Minutes, DryingRack::HoursNeeded(bInRain));
			case EPlaceableKind::CheeseShelf:
				return GetHoursUntil(Minutes, CheeseAging::GradeFirstDays[CheeseAging::Grade(Minutes / MinutesPerDay)] * 24);
			case EPlaceableKind::Loom:
				return GetHoursUntil(Minutes, InThing.Waiting * Loom::HoursPerCloth);
			default:
				return GetHoursUntil(Minutes, (GetCellarSteps(Minutes) + 1) * WineCellar::DaysPerStep * 24);
		}
	}
}
