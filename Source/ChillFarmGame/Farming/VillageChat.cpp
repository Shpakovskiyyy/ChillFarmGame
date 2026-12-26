#include "VillageChat.h"

#include "Birthdays.h"

#include "Math/RandomStream.h"


namespace VillageChatPrivate
{
	// The newest deed the line can be about, null when there is none.
	const FVillagerMemory* FindDeed(const FVillageChatLine& InLine, const FVillagerMoment& InMoment, int32 InOther)
	{
		if (!InLine.Deed.IsSet()) return nullptr;
		return InMoment.Memories.FindByPredicate([&InLine, &InMoment, InOther](const FVillagerMemory& InMemory)
		{
			// Old news is for a talk with the farmer.
			if (InMemory.Deed.Kind != InLine.Deed.GetValue() || InMemory.News == EVillagerNews::LongAgo) return false;
			const int32 About = InMemory.Deed.About;
			if (About == INDEX_NONE) return !InLine.bOwnDeed;
			return InLine.bOwnDeed ? About == InMoment.Villager : About != InMoment.Villager && About != InOther;
		});
	}

	// The newest scene the line can be about. Nobody is told what they were in themselves.
	const FHappeningMemory* FindHappening(const FVillageChatLine& InLine, const FVillagerMoment& InMoment, int32 InOther)
	{
		const auto* Memory = InLine.Topic.Find(InMoment.Happenings);
		return Memory && !Memory->Cast.Contains(InOther) ? Memory : nullptr;
	}

	// Somebody who is not there. The same one for the whole exchange.
	int32 FindThird(const FVillageCast& InCast, const FVillagerMoment& InMoment, int32 InOther)
	{
		const int32 Count = InCast.People.Num();
		for (int32 Step = 0; Step < Count; ++Step)
		{
			const int32 Third = (InMoment.Day + InMoment.Villager + Step) % Count;
			if (Third != InMoment.Villager && Third != InOther) return Third;
		}
		return INDEX_NONE;
	}

	FText GetPersonName(const FVillageCast& InCast, int32 InVillager)
	{
		return InCast.People.IsValidIndex(InVillager) ? InCast.People[InVillager].Name : FText::GetEmpty();
	}

	// About something that is only true now and then, so it cannot wait for its turn. Every day has a morning.
	bool IsNews(const FVillageChatLine& InLine)
	{
		if (InLine.Deed.IsSet() || InLine.Topic.IsSet()) return true;
		return InLine.Event.IsSet() && InLine.Event != EVillagerEvent::Morning && InLine.Event != EVillagerEvent::Evening;
	}

	uint32 HashLine(const FVillageChatLine& InLine)
	{
		// Of the text: names hash differently from run to run.
		return FCrc::StrCrc32(InLine.Id);
	}
}


namespace VillageChat
{
	using namespace VillageChatPrivate;

	bool Fits(const FVillageChatLine& InLine, const FVillageCast& InCast, const FVillagerMoment& InMoment, int32 InOther)
	{
		if (!InCast.People.IsValidIndex(InMoment.Villager) || InLine.IsCall() != (InOther == INDEX_NONE)) return false;
		const auto& Person = InCast.People[InMoment.Villager];
		if (InLine.Trait.IsSet() && !Person.Has(InLine.Trait.GetValue())) return false;
		if (InLine.Past.IsSet() && Person.Past != InLine.Past.GetValue()) return false;
		if (InLine.Want.IsSet() && Person.Want != InLine.Want.GetValue()) return false;
		if (InOther != INDEX_NONE)
		{
			if (!InCast.People.IsValidIndex(InOther) || InOther == InMoment.Villager) return false;
			if (InLine.Tie.IsSet() && InCast.GetTie(InMoment.Villager, InOther) != InLine.Tie.GetValue()) return false;
			if (InLine.ReplyTrait.IsSet() && !InCast.People[InOther].Has(InLine.ReplyTrait.GetValue())) return false;
			// Nobody tells people about their own birthday.
			if (InLine.Event == EVillagerEvent::OtherBirthday && Birthdays::IsBirthday(InOther, InMoment.Day)) return false;
		}
		if (InMoment.Hearts < InLine.MinHearts) return false;
		if (InLine.Sky.IsSet() && InMoment.Sky != InLine.Sky.GetValue()) return false;
		if (InLine.Season.IsSet() && InMoment.Season != InLine.Season.GetValue()) return false;
		if (InLine.Event.IsSet() && !InMoment.Events.Contains(InLine.Event.GetValue())) return false;
		if (InLine.Topic.IsSet() && !FindHappening(InLine, InMoment, InOther)) return false;
		return !InLine.Deed.IsSet() || FindDeed(InLine, InMoment, InOther) != nullptr;
	}

	const FVillageChatLine* Pick(TConstArrayView<FVillageChatLine> InLines, const FVillageCast& InCast, const FVillagerMoment& InMoment,
		int32 InOther, TConstArrayView<FName> InRecent, int32 InSeed)
	{
		constexpr uint32 Turns = 3;
		TArray<const FVillageChatLine*> Fitting;
		for (const auto& Line : InLines) if (Fits(Line, InCast, InMoment, InOther)) Fitting.Add(&Line);

		auto Fresh = Fitting.FilterByPredicate([&InRecent](const FVillageChatLine* InLine) { return !InRecent.Contains(FName(InLine->Id)); });
		const auto Today = static_cast<uint32>(FMath::Max(0, InMoment.Day)) % Turns;
		const auto OfToday = Fresh.FilterByPredicate([Today](const FVillageChatLine* InLine) { return IsNews(*InLine) || HashLine(*InLine) % Turns == Today; });
		if (!OfToday.IsEmpty()) Fresh = OfToday;
		if (Fresh.IsEmpty())
		{
			// What was said longest ago.
			const FVillageChatLine* Oldest = nullptr;
			int32 OldestPlace = MAX_int32;
			for (const auto* Line : Fitting)
			{
				const int32 Place = InRecent.FindLast(FName(Line->Id));
				if (Place >= OldestPlace) continue;
				Oldest = Line;
				OldestPlace = Place;
			}
			return Oldest;
		}

		const auto GetWeight = [](const FVillageChatLine& InLine)
		{
			// What happens now is on everybody's mind.
			constexpr int32 NewsWeight = 4;
			constexpr int32 PersonWeight = 2;
			int32 Weight = 1;
			for (const auto bSet : { InLine.Sky.IsSet(), InLine.Event.IsSet(), InLine.Deed.IsSet(), InLine.Topic.IsSet() }) if (bSet) Weight += NewsWeight;
			for (const auto bSet : { InLine.Tie.IsSet(), InLine.Trait.IsSet(), InLine.ReplyTrait.IsSet(), InLine.Past.IsSet(), InLine.Want.IsSet(), InLine.Season.IsSet(), InLine.MinHearts > 0 })
			{
				if (bSet) Weight += PersonWeight;
			}
			return Weight;
		};
		int32 Total = 0;
		for (const auto* Line : Fresh) Total += GetWeight(*Line);
		const FRandomStream Stream(InSeed);
		int32 Draw = Stream.RandHelper(Total);
		for (const auto* Line : Fresh)
		{
			Draw -= GetWeight(*Line);
			if (Draw < 0) return Line;
		}
		return Fresh.Last();
	}

	FText Format(const FText& InText, const FVillageChatLine& InLine, const FVillageCast& InCast, const FVillagerMoment& InMoment, int32 InOther)
	{
		const auto* Deed = FindDeed(InLine, InMoment, InOther);
		FFormatNamedArguments Arguments;
		Arguments.Add(TEXT("Me"), GetPersonName(InCast, InMoment.Villager));
		Arguments.Add(TEXT("Other"), GetPersonName(InCast, InOther));
		Arguments.Add(TEXT("Third"), GetPersonName(InCast, FindThird(InCast, InMoment, InOther)));
		Arguments.Add(TEXT("About"), GetPersonName(InCast, Deed ? Deed->Deed.About : INDEX_NONE));
		Arguments.Add(TEXT("Thing"), Deed ? Deed->Thing : FText::GetEmpty());
		const auto* Happening = FindHappening(InLine, InMoment, InOther);
		const auto GetPlayer = [Happening](int32 InRole) { return Happening && Happening->Cast.IsValidIndex(InRole) ? Happening->Cast[InRole] : INDEX_NONE; };
		Arguments.Add(TEXT("First"), GetPersonName(InCast, GetPlayer(0)));
		Arguments.Add(TEXT("Second"), GetPersonName(InCast, GetPlayer(1)));
		Arguments.Add(TEXT("Festival"), InMoment.Festival);
		Arguments.Add(TEXT("Days"), InMoment.DaysToFestival);
		Arguments.Add(TEXT("Birthday"), InMoment.Birthday);
		Arguments.Add(TEXT("Crop"), InMoment.Crop);
		return FText::Format(InText, Arguments);
	}

	float GetSeconds(const FText& InText)
	{
		constexpr float LeastSeconds = 2.f;
		constexpr float SecondsPerLetter = 0.055f;
		return FMath::Max(LeastSeconds, InText.ToString().Len() * SecondsPerLetter);
	}

	int32 GetExchanges(EVillagerTie InTie)
	{
		return InTie == EVillagerTie::OldFriends || InTie == EVillagerTie::Cousins ? 2 : 1;
	}
}
