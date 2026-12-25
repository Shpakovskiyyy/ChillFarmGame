#include "VillagerTalk.h"

#include "Math/RandomStream.h"


namespace VillagerTalkPrivate
{
	const FVillagerHeard* FindHeard(TConstArrayView<FVillagerHeard> InHeard, int32 InVillager, const FName& InLine)
	{
		return InHeard.FindByPredicate([InVillager, &InLine](const FVillagerHeard& InEntry) { return InEntry.Villager == InVillager && InEntry.Line == InLine; });
	}

	bool FitsOther(const FVillagerLine& InLine, const FVillageCast& InCast, int32 InVillager, int32 InOther)
	{
		if (InLine.Tie.IsSet() && InCast.GetTie(InVillager, InOther) != InLine.Tie.GetValue()) return false;
		if (InLine.OtherPast.IsSet() && InCast.People[InOther].Past != InLine.OtherPast.GetValue()) return false;
		return !InLine.OtherWant.IsSet() || InCast.People[InOther].Want == InLine.OtherWant.GetValue();
	}

	// The newest deed the line can be about. Null when there is none, and for lines about something else.
	const FVillagerMemory* FindMemory(const FVillagerLine& InLine, const FVillageCast& InCast, const FVillagerMoment& InMoment)
	{
		if (!InLine.Deed.IsSet()) return nullptr;
		return InMoment.Memories.FindByPredicate([&InLine, &InCast, &InMoment](const FVillagerMemory& InMemory)
		{
			if (InMemory.Deed.Kind != InLine.Deed.GetValue()) return false;
			if (InMemory.News != InLine.News && !(InMemory.News == EVillagerNews::Relayed && InLine.News == EVillagerNews::Told)) return false;

			const int32 About = InMemory.Deed.About;
			return About == InMoment.Villager || !InCast.People.IsValidIndex(About) || FitsOther(InLine, InCast, InMoment.Villager, About);
		});
	}

	// The newest story the line fits. Null when there is none, and for lines about something else.
	const FVillagerStoryPart* FindStoryPart(const FVillagerLine& InLine, const FVillagerMoment& InMoment)
	{
		if (!InLine.Story) return nullptr;
		return InMoment.Stories.FindByPredicate([&InLine](const FVillagerStoryPart& InPart)
		{
			if (InPart.Story != FName(InLine.Story) || InPart.Role != InLine.StoryRole) return false;
			if (InLine.Choice != INDEX_NONE && InPart.Choice != InLine.Choice) return false;
			return InLine.StoryStep == INDEX_NONE ? InPart.Step != VillageStories::Done : InPart.Step == InLine.StoryStep;
		});
	}

	// The same for the names in the text. The story has often gone on by the time a line is written on the screen.
	const FVillagerStoryPart* FindToldStory(const FVillagerLine& InLine, const FVillagerMoment& InMoment)
	{
		if (!InLine.Story) return nullptr;
		if (const auto* Part = FindStoryPart(InLine, InMoment)) return Part;
		return InMoment.Stories.FindByPredicate([&InLine](const FVillagerStoryPart& InPart) { return InPart.Story == FName(InLine.Story) && InPart.Role == InLine.StoryRole; });
	}

	// Who {Other} is: INDEX_NONE when nobody is what the line needs.
	int32 FindOther(const FVillagerLine& InLine, const FVillageCast& InCast, const FVillagerMoment& InMoment)
	{
		if (const auto* Part = FindToldStory(InLine, InMoment)) return Part->Role == EVillageStoryRole::First ? Part->Second : Part->First;
		if (const auto* Memory = FindMemory(InLine, InCast, InMoment)) return Memory->Deed.About;
		for (int32 Step = 1; Step < InCast.People.Num(); ++Step)
		{
			const int32 Other = (InMoment.Villager + Step) % InCast.People.Num();
			if (FitsOther(InLine, InCast, InMoment.Villager, Other)) return Other;
		}
		return INDEX_NONE;
	}

	FText GetPersonName(const FVillageCast& InCast, int32 InVillager)
	{
		return InCast.People.IsValidIndex(InVillager) ? InCast.People[InVillager].Name : FText::GetEmpty();
	}
}


namespace VillagerTalk
{
	using namespace VillagerTalkPrivate;

	bool Fits(const FVillagerLine& InLine, const FVillageCast& InCast, const FVillagerMoment& InMoment)
	{
		if (!InCast.People.IsValidIndex(InMoment.Villager)) return false;
		const auto& Person = InCast.People[InMoment.Villager];
		if (InLine.Villager != INDEX_NONE && InLine.Villager != InMoment.Villager) return false;
		if (InMoment.Hearts < InLine.MinHearts) return false;
		if (InLine.Trait.IsSet() && !Person.Has(InLine.Trait.GetValue())) return false;
		if (InLine.Past.IsSet() && Person.Past != InLine.Past.GetValue()) return false;
		if (InLine.Want.IsSet() && Person.Want != InLine.Want.GetValue()) return false;
		if (InLine.Secret.IsSet() && Person.Secret != InLine.Secret.GetValue()) return false;
		if (InLine.Story)
		{
			if (!FindStoryPart(InLine, InMoment)) return false;
		}
		else if (InLine.Deed.IsSet())
		{
			if (!FindMemory(InLine, InCast, InMoment)) return false;
		}
		else if ((InLine.Tie.IsSet() || InLine.OtherPast.IsSet() || InLine.OtherWant.IsSet()) && FindOther(InLine, InCast, InMoment) == INDEX_NONE)
		{
			return false;
		}
		if (InLine.Topic.IsSet() && !InLine.Topic.Find(InMoment.Happenings)) return false;
		if (InLine.Sky.IsSet() && InMoment.Sky != InLine.Sky.GetValue()) return false;
		if (InLine.Season.IsSet() && InMoment.Season != InLine.Season.GetValue()) return false;
		return !InLine.Event.IsSet() || InMoment.Events.Contains(InLine.Event.GetValue());
	}

	int32 GetScore(const FVillagerLine& InLine)
	{
		// What happens now comes before who they are: that can be told on any day. The steps are wider than
		// everything a line can add below, so the order holds whatever else it asks for.
		constexpr int32 StoryScore = 100;
		constexpr int32 EventScore = 30;
		constexpr int32 DeedScore = 20;
		constexpr int32 SkyScore = 10;
		int32 Score = InLine.Priority;
		// A step of a story cannot wait. What others say about it, and what is said later, can.
		const auto bStep = InLine.StoryStep != INDEX_NONE && InLine.StoryStep != VillageStories::Done && InLine.StoryRole != EVillageStoryRole::Witness;
		if (InLine.Story) Score += bStep ? StoryScore : DeedScore;
		if (InLine.Event.IsSet()) Score += EventScore;
		if (InLine.Deed.IsSet() || InLine.Topic.IsSet()) Score += DeedScore;
		if (InLine.Sky.IsSet()) Score += SkyScore;
		for (const auto bSet : { InLine.Villager != INDEX_NONE, InLine.Trait.IsSet(), InLine.Past.IsSet(), InLine.Want.IsSet(), InLine.Secret.IsSet(),
			InLine.Tie.IsSet(), InLine.OtherPast.IsSet(), InLine.OtherWant.IsSet(), InLine.Deed.IsSet() && InLine.News == EVillagerNews::Relayed,
			InLine.Season.IsSet(), InLine.MinHearts > 0 })
		{
			if (bSet) ++Score;
		}
		return Score;
	}

	const FVillagerLine* Pick(TConstArrayView<FVillagerLine> InLines, const FVillageCast& InCast, const FVillagerMoment& InMoment,
		TConstArrayView<FVillagerHeard> InHeard, int32 InSeed)
	{
		int32 SaidToday = 0;
		// One deed a day: three comments on the same gift are two too many. The same goes for happenings.
		auto bSpokeOfDeed = false;
		auto bSpokeOfHappening = false;
		for (const auto& Entry : InHeard)
		{
			if (Entry.Villager != InMoment.Villager || Entry.Day != InMoment.Day) continue;
			++SaidToday;
			const auto* Said = InLines.FindByPredicate([&Entry](const FVillagerLine& InLine) { return FName(InLine.Id) == Entry.Line; });
			if (Said && Said->Deed.IsSet()) bSpokeOfDeed = true;
			if (Said && Said->Topic.IsSet()) bSpokeOfHappening = true;
		}
		const auto* Last = SaidToday >= LinesPerDay ? FindLast(InLines, InHeard, InMoment.Villager) : nullptr;
		if (Last && !Fits(*Last, InCast, InMoment)) Last = nullptr;

		TArray<const FVillagerLine*> Best;
		int32 BestScore = MIN_int32;
		// When everything was heard lately, what was heard longest ago.
		const FVillagerLine* Oldest = nullptr;
		int32 OldestDay = MAX_int32;
		for (const auto& Line : InLines)
		{
			// After enough lines for a day only a story goes on.
			if (Last && !Line.Story) continue;
			if ((bSpokeOfDeed && Line.Deed.IsSet()) || (bSpokeOfHappening && Line.Topic.IsSet()) || !Fits(Line, InCast, InMoment)) continue;

			const auto* Heard = FindHeard(InHeard, InMoment.Villager, FName(Line.Id));
			if (Heard && Heard->Day < OldestDay)
			{
				Oldest = &Line;
				OldestDay = Heard->Day;
			}
			if (Heard && InMoment.Day - Heard->Day < Line.RepeatDays) continue;

			const int32 Score = GetScore(Line);
			if (Score < BestScore) continue;
			if (Score > BestScore) Best.Reset();
			BestScore = Score;
			Best.Add(&Line);
		}
		if (Best.IsEmpty()) return Last ? Last : Oldest;

		// The same after a reload.
		const auto Villager = HashCombine(GetTypeHash(InSeed), GetTypeHash(InMoment.Villager));
		const auto Moment = HashCombine(GetTypeHash(InMoment.Day), GetTypeHash(SaidToday));
		const FRandomStream Stream(static_cast<int32>(HashCombine(Villager, Moment)));
		return Best[Stream.RandHelper(Best.Num())];
	}

	void Remember(TArray<FVillagerHeard>& InOutHeard, int32 InVillager, const FVillagerLine& InLine, int32 InDay)
	{
		const FName Id(InLine.Id);
		InOutHeard.RemoveAll([InVillager, &Id](const FVillagerHeard& InEntry) { return InEntry.Villager == InVillager && InEntry.Line == Id; });
		auto& Entry = InOutHeard.AddDefaulted_GetRef();
		Entry.Villager = InVillager;
		Entry.Line = Id;
		Entry.Day = InDay;
	}

	const FVillagerLine* FindLast(TConstArrayView<FVillagerLine> InLines, TConstArrayView<FVillagerHeard> InHeard, int32 InVillager)
	{
		for (int32 Index = InHeard.Num() - 1; Index >= 0; --Index)
		{
			if (InHeard[Index].Villager != InVillager) continue;
			const auto Id = InHeard[Index].Line;
			return InLines.FindByPredicate([&Id](const FVillagerLine& InLine) { return FName(InLine.Id) == Id; });
		}
		return nullptr;
	}

	FText Format(const FVillagerLine& InLine, const FVillageCast& InCast, const FVillagerMoment& InMoment)
	{
		const auto* Memory = FindMemory(InLine, InCast, InMoment);
		FFormatNamedArguments Arguments;
		Arguments.Add(TEXT("Me"), GetPersonName(InCast, InMoment.Villager));
		Arguments.Add(TEXT("Other"), GetPersonName(InCast, FindOther(InLine, InCast, InMoment)));
		const auto* Part = FindToldStory(InLine, InMoment);
		const auto* Happening = InLine.Topic.Find(InMoment.Happenings);
		const auto GetPlayer = [Happening](int32 InRole) { return Happening && Happening->Cast.IsValidIndex(InRole) ? Happening->Cast[InRole] : INDEX_NONE; };
		Arguments.Add(TEXT("First"), GetPersonName(InCast, GetPlayer(0)));
		Arguments.Add(TEXT("Second"), GetPersonName(InCast, Part ? Part->Second : GetPlayer(1)));
		Arguments.Add(TEXT("Teller"), GetPersonName(InCast, Memory ? Memory->Teller : INDEX_NONE));
		Arguments.Add(TEXT("Thing"), Memory ? Memory->Thing : FText::GetEmpty());
		Arguments.Add(TEXT("Festival"), InMoment.Festival);
		Arguments.Add(TEXT("Days"), InMoment.DaysToFestival);
		Arguments.Add(TEXT("Birthday"), InMoment.Birthday);
		Arguments.Add(TEXT("Wanted"), InMoment.Wanted);
		Arguments.Add(TEXT("Crop"), InMoment.Crop);
		return FText::Format(InLine.Text, Arguments);
	}
}
