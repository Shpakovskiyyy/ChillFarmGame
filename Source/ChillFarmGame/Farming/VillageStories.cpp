#include "VillageStories.h"

#include "VillageLife.h"

#include "Math/RandomStream.h"

#define LOCTEXT_NAMESPACE "VillageStories"


namespace VillageStoriesPrivate
{
	const FVillageStory* FindStory(const FName& InId)
	{
		return VillageStories::GetBook().FindByPredicate([&InId](const FVillageStory& InStory) { return FName(InStory.Id) == InId; });
	}

	bool WasTold(TConstArrayView<FVillageStoryRecord> InRecords, const FVillageStory& InStory, int32 InFirst)
	{
		return InRecords.ContainsByPredicate([&InStory, InFirst](const FVillageStoryRecord& InRecord)
		{
			return InRecord.Story == FName(InStory.Id) && (!InStory.bOncePerPerson || InRecord.First == InFirst);
		});
	}
}


namespace VillageStories
{
	using namespace VillageStoriesPrivate;

	FVillageCast GetPeople(int32 InSeed, TConstArrayView<FVillageStoryRecord> InRecords, int32 InCount)
	{
		auto Folk = VillagePeople::Make(InSeed, InCount);
		for (const auto& Record : InRecords)
		{
			const auto* Story = Record.bDone ? FindStory(Record.Story) : nullptr;
			if (!Story || !Story->Endings.IsValidIndex(Record.Choice)) continue;
			if (const auto& Tie = Story->Endings[Record.Choice].Tie; Tie.IsSet()) Folk.SetTie(Record.First, Record.Second, Tie.GetValue());
		}
		return Folk;
	}

	const FVillageStoryStep* GetStep(TConstArrayView<FVillageStoryRecord> InRecords)
	{
		if (InRecords.IsEmpty() || InRecords.Last().bDone) return nullptr;
		// Null also when the story has left the book since: then another one may begin.
		const auto* Story = FindStory(InRecords.Last().Story);
		return Story && Story->Steps.IsValidIndex(InRecords.Last().Step) ? &Story->Steps[InRecords.Last().Step] : nullptr;
	}

	bool IsAt(TConstArrayView<FVillageStoryRecord> InRecords, EVillageStoryGoal InGoal, int32 InVillager)
	{
		const auto* Step = GetStep(InRecords);
		if (!Step || Step->Goal != InGoal) return false;
		const auto& Record = InRecords.Last();
		if (Step->bEither) return InVillager == Record.First || InVillager == Record.Second;
		return InVillager == (Step->Who == EVillageStoryRole::First ? Record.First : Record.Second);
	}

	bool TryStart(FVillageLife& InOutLife, const FVillageCast& InCast, int32 InSeed, int32 InDay, bool bInAnyway)
	{
		auto& Records = InOutLife.Stories;
		if (GetStep(Records)) return false;
		if (!bInAnyway && !Records.IsEmpty() && InDay - Records.Last().StepDay < RestDays) return false;

		// By story: one that many can play is not told more often for it.
		TArray<TArray<FVillageStoryRecord>> Stories;
		for (const auto& Story : GetBook())
		{
			TArray<FVillageStoryRecord> Possible;
			for (int32 First = 0; First < InCast.People.Num(); ++First)
			{
				if (WasTold(Records, Story, First)) continue;
				if (!bInAnyway && InOutLife.GetHearts(First) < Story.FirstHearts) continue;
				for (int32 Second = 0; Second < InCast.People.Num(); ++Second)
				{
					if (Second == First || (Story.Tie.IsSet() && InCast.GetTie(First, Second) != Story.Tie.GetValue())) continue;
					if (!bInAnyway && InOutLife.GetHearts(Second) < Story.SecondHearts) continue;
					auto& Record = Possible.AddDefaulted_GetRef();
					Record.Story = FName(Story.Id);
					Record.First = First;
					Record.Second = Second;
					Record.StepDay = InDay;
				}
			}
			if (!Possible.IsEmpty()) Stories.Add(MoveTemp(Possible));
		}
		if (Stories.IsEmpty()) return false;

		constexpr int32 StorySalt = 0x5709;
		const FRandomStream Stream(static_cast<int32>(HashCombine(HashCombine(GetTypeHash(InSeed), GetTypeHash(Records.Num())), GetTypeHash(StorySalt))));
		const auto& Possible = Stories[Stream.RandHelper(Stories.Num())];
		Records.Add(Possible[Stream.RandHelper(Possible.Num())]);
		return true;
	}

	void Update(FVillageLife& InOutLife, int32 InDay)
	{
		const auto* Step = GetStep(InOutLife.Stories);
		if (Step && Step->Goal == EVillageStoryGoal::Wait && InDay - InOutLife.Stories.Last().StepDay >= Step->Days) Advance(InOutLife, InDay);
	}

	void Advance(FVillageLife& InOutLife, int32 InDay, int32 InAnswer)
	{
		const auto* Step = GetStep(InOutLife.Stories);
		if (!Step) return;

		auto& Record = InOutLife.Stories.Last();
		if (Step->Goal == EVillageStoryGoal::Choose) Record.Choice = InAnswer;
		++Record.Step;
		Record.StepDay = InDay;

		const auto* Story = FindStory(Record.Story);
		if (Story->Steps.IsValidIndex(Record.Step)) return;
		Record.bDone = true;
		if (!Story->Endings.IsValidIndex(Record.Choice)) return;
		const auto& Ending = Story->Endings[Record.Choice];
		InOutLife.AddFriendPoints(Record.First, Ending.FirstPoints);
		InOutLife.AddFriendPoints(Record.Second, Ending.SecondPoints);
	}

	TArray<FVillagerStoryPart> GetParts(TConstArrayView<FVillageStoryRecord> InRecords, int32 InVillager)
	{
		TArray<FVillagerStoryPart> Parts;
		for (int32 Index = InRecords.Num() - 1; Index >= 0; --Index)
		{
			const auto& Record = InRecords[Index];
			auto& Part = Parts.AddDefaulted_GetRef();
			Part.Story = Record.Story;
			Part.Step = Record.bDone ? Done : Record.Step;
			Part.Choice = Record.Choice;
			Part.Role = InVillager == Record.First ? EVillageStoryRole::First : InVillager == Record.Second ? EVillageStoryRole::Second : EVillageStoryRole::Witness;
			Part.First = Record.First;
			Part.Second = Record.Second;
		}
		return Parts;
	}

	FText DescribeStep(TConstArrayView<FVillageStoryRecord> InRecords, const FVillageCast& InCast)
	{
		const auto* Step = GetStep(InRecords);
		if (!Step) return FText::GetEmpty();
		const auto& Record = InRecords.Last();
		return FText::Format(LOCTEXT("Step", "{0}: {1}"), FindStory(Record.Story)->Name, FormatNames(Step->Hint, Record, InCast));
	}

	FText FormatNames(const FText& InText, const FVillageStoryRecord& InRecord, const FVillageCast& InCast)
	{
		if (!InCast.People.IsValidIndex(InRecord.First) || !InCast.People.IsValidIndex(InRecord.Second)) return FText::GetEmpty();
		FFormatNamedArguments Arguments;
		Arguments.Add(TEXT("First"), InCast.People[InRecord.First].Name);
		Arguments.Add(TEXT("Second"), InCast.People[InRecord.Second].Name);
		return FText::Format(InText, Arguments);
	}

	FText GetReply(TConstArrayView<FVillageStoryRecord> InRecords, const FVillageCast& InCast, int32 InAnswer)
	{
		if (InRecords.IsEmpty()) return FText::GetEmpty();
		const auto& Record = InRecords.Last();
		const auto* Story = FindStory(Record.Story);
		if (!Story || !Story->Steps.IsValidIndex(Record.Step - 1)) return FText::GetEmpty();
		const auto& Answers = Story->Steps[Record.Step - 1].Answers;
		return Answers.IsValidIndex(InAnswer) ? FormatNames(Answers[InAnswer].Reply, Record, InCast) : FText::GetEmpty();
	}
}

#undef LOCTEXT_NAMESPACE
