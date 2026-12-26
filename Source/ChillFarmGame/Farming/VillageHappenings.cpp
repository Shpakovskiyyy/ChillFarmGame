#include "VillageHappenings.h"

#include "Algo/Reverse.h"
#include "Math/RandomStream.h"


namespace VillageHappeningsPrivate
{
	int32 Mix(int32 InSeed, int32 InNumber, uint32 InSalt)
	{
		return static_cast<int32>(HashCombine(HashCombine(GetTypeHash(InSeed), GetTypeHash(InNumber)), InSalt));
	}

	// Of the text: names hash differently from run to run.
	uint32 HashId(const TCHAR* InId)
	{
		return FCrc::StrCrc32(InId);
	}

	bool IsRare(const FName& InId)
	{
		const auto* Happening = VillageHappenings::Find(InId);
		return Happening && Happening->Mark == EVillageMark::None;
	}

	const FVillageHappeningRecord* FindLast(const FVillageHappeningsSave& InSave, TFunctionRef<bool(const FVillageHappeningRecord&)> InIs)
	{
		for (int32 Index = InSave.Records.Num() - 1; Index >= 0; --Index) if (InIs(InSave.Records[Index])) return &InSave.Records[Index];
		return nullptr;
	}

	int32 CountToday(const FVillageHappeningsSave& InSave, int32 InDay, TFunctionRef<bool(const FVillageHappeningRecord&)> InIs)
	{
		int32 Count = 0;
		for (const auto& Record : InSave.Records) if (Record.Day == InDay && InIs(Record)) ++Count;
		return Count;
	}

	// Unset when they cannot play it at all.
	TOptional<int32> GetPoints(const FHappeningRole& InRole, const FVillageCast& InFolk, int32 InVillager, int32 InFirst, int32 InHearts, const FVillageMark* InMark)
	{
		constexpr int32 DislikePoints = 2;
		constexpr int32 TiePoints = 2;
		constexpr int32 HeartsPerPoint = 2;
		const auto& Person = InFolk.People[InVillager];
		const auto bIsMarked = InMark && InMark->Who == InVillager;
		if ((InRole.bMarked && !bIsMarked) || (InRole.bNotMarked && bIsMarked)) return {};
		if (InRole.Secret.IsSet() && Person.Secret != InRole.Secret.GetValue()) return {};

		int32 Points = InRole.bFriend ? InHearts / HeartsPerPoint : 0;
		for (const auto Trait : InRole.Likes) if (Person.Has(Trait)) ++Points;
		for (const auto Trait : InRole.Dislikes) if (Person.Has(Trait)) Points -= DislikePoints;
		if (InRole.Tie.IsSet() && InFirst != INDEX_NONE && InFolk.GetTie(InFirst, InVillager) == InRole.Tie.GetValue()) Points += TiePoints;
		return Points >= InRole.LeastPoints ? Points : TOptional<int32>();
	}
}


/* FVillageHappeningsSave */

const FVillageMark* FVillageHappeningsSave::FindMark(EVillageMark InKind, int32 InDay) const
{
	return Marks.FindByPredicate([InKind, InDay](const FVillageMark& InMark) { return InMark.Kind == InKind && InMark.Day == InDay; });
}

void FVillageHappeningsSave::SetMark(EVillageMark InKind, int32 InWho, int32 InDay)
{
	ClearMark(InKind);
	auto& Mark = Marks.AddDefaulted_GetRef();
	Mark.Kind = InKind;
	Mark.Who = InWho;
	Mark.Day = InDay;
}

void FVillageHappeningsSave::ClearMark(EVillageMark InKind)
{
	Marks.RemoveAll([InKind](const FVillageMark& InMark) { return InMark.Kind == InKind; });
}

void FVillageHappeningsSave::Record(FVillageHappeningRecord InRecord)
{
	const int32 Day = InRecord.Day;
	Records.RemoveAll([Day](const FVillageHappeningRecord& InOld) { return Day - InOld.Day > VillageHappenings::RecordDays; });
	Records.Add(MoveTemp(InRecord));
}

void FVillageHappeningsSave::Amend(FName InHappening, FName InEnding)
{
	for (int32 Index = Records.Num() - 1; Index >= 0; --Index)
	{
		if (Records[Index].Happening != InHappening) continue;
		Records[Index].Ending = InEnding;
		return;
	}
}


/* FHappeningTopic */

const FHappeningMemory* FHappeningTopic::Find(TConstArrayView<FHappeningMemory> InMemories) const
{
	if (!Happening) return nullptr;
	return InMemories.FindByPredicate([this](const FHappeningMemory& InMemory)
	{
		if (InMemory.Happening != FName(Happening) || InMemory.Role != Role) return false;
		return (!Ending || InMemory.Ending == FName(Ending)) && (Theme == INDEX_NONE || InMemory.Theme == Theme);
	});
}


/* FHappening */

const FHappeningStep* FHappening::FindStep(const TCHAR* InId) const
{
	return Steps.FindByPredicate([InId](const FHappeningStep& InStep) { return FCString::Strcmp(InStep.Id, InId) == 0; });
}


/* VillageHappenings */

namespace VillageHappenings
{
	using namespace VillageHappeningsPrivate;

	const FHappening* Find(FName InId)
	{
		return GetBook().FindByPredicate([&InId](const FHappening& InHappening) { return FName(InHappening.Id) == InId; });
	}

	bool IsDay(const FVillageHappeningsSave& InSave, int32 InSeed, int32 InDay)
	{
		constexpr uint32 DaySalt = 0xE7E27;
		// What came to nothing does not count, and neither does what is from a later day after the clock was set back.
		const auto* Last = FindLast(InSave, [InDay](const FVillageHappeningRecord& InRecord)
		{
			return !InRecord.Ending.IsNone() && InRecord.Day <= InDay && IsRare(InRecord.Happening);
		});
		const int32 Gap = InDay - (Last ? Last->Day : 0);
		if (Gap < GapDays) return false;
		return Gap >= LongestGapDays || FRandomStream(Mix(InSeed, InDay, DaySalt)).FRand() < ChancePerDay;
	}

	TArray<int32> ChooseCast(const FHappening& InHappening, const FVillageCast& InFolk, const FVillageHappeningsSave& InSave,
		const FHappeningView& InView, int32 InSeed, bool bInAnyway)
	{
		if (!InView.Farmer.IsSet()) return {};
		constexpr double AnyReach = 5000.0;
		const auto LeastReach = bInAnyway ? 0.0 : InHappening.LeastReach;
		const auto MostReach = bInAnyway ? AnyReach : InHappening.MostReach;
		const FRandomStream Stream(Mix(InSeed, InView.Day, HashId(InHappening.Id)));
		const auto* Mark = InHappening.Mark == EVillageMark::None ? nullptr : InSave.FindMark(InHappening.Mark, InView.Day);

		// Only who is near counts, so a town with many people costs no more.
		TArray<int32> Near;
		for (int32 Villager = 0; Villager < FMath::Min(InView.Villagers.Num(), InFolk.People.Num()); ++Villager)
		{
			const auto& Person = InView.Villagers[Villager];
			const auto Distance = FVector2D::Distance(Person.Place, InView.Farmer.GetValue());
			if (!Person.bOutside || !Person.bFree || Distance < LeastReach || Distance > MostReach) continue;
			// Asked last: it is the costly part.
			if (!InView.CanWalkUp || InView.CanWalkUp(Villager)) Near.Add(Villager);
		}

		TArray<int32> Cast;
		for (const auto& Role : InHappening.Roles)
		{
			TArray<int32> Best;
			int32 BestPoints = MIN_int32;
			for (const int32 Villager : Near)
			{
				if (Cast.Contains(Villager)) continue;
				const auto bLeads = Cast.IsEmpty();
				if (bLeads && !bInAnyway && InHappening.bOncePerPerson && CountToday(InSave, InView.Day, [&InHappening, Villager](const FVillageHappeningRecord& InRecord)
				{
					return InRecord.Happening == FName(InHappening.Id) && InRecord.Cast.Num() > 0 && InRecord.Cast[0] == Villager;
				}) > 0) continue;

				const auto Points = GetPoints(Role, InFolk, Villager, bLeads ? INDEX_NONE : Cast[0], InView.Villagers[Villager].Hearts, Mark);
				if (!Points.IsSet() || Points.GetValue() < BestPoints) continue;
				if (Points.GetValue() > BestPoints) Best.Reset();
				BestPoints = Points.GetValue();
				Best.Add(Villager);
			}
			if (Best.IsEmpty()) return {};
			Cast.Add(Best[Stream.RandHelper(Best.Num())]);
		}
		return Cast;
	}

	EHappeningBlock WhyNot(const FHappening& InHappening, const FVillageCast& InFolk, const FVillageHappeningsSave& InSave,
		const FHappeningView& InView, int32 InSeed, bool bInAnyway, TArray<int32>& OutCast)
	{
		OutCast.Reset();
		if (!InView.Farmer.IsSet()) return EHappeningBlock::FarmerAway;
		if (InView.bBusy) return EHappeningBlock::FarmerBusy;

		const FName Id(InHappening.Id);
		const auto IsThis = [&Id](const FVillageHappeningRecord& InRecord) { return InRecord.Happening == Id; };
		const auto bAroundMark = InHappening.Mark != EVillageMark::None;
		if (bAroundMark && !InSave.FindMark(InHappening.Mark, InView.Day)) return EHappeningBlock::NoMark;
		// One mark of a kind at a time.
		for (const auto& Step : InHappening.Steps)
		{
			for (const auto& Effect : Step.Effects)
			{
				if (Effect.Kind == EHappeningEffect::SetMark && InSave.FindMark(Effect.Mark, InView.Day)) return EHappeningBlock::HasMark;
			}
		}

		if (!bInAnyway && bAroundMark)
		{
			constexpr uint32 ChanceSalt = 0xC4A2CE;
			const int32 Tries = CountToday(InSave, InView.Day, IsThis);
			const int32 Done = CountToday(InSave, InView.Day, [&IsThis](const FVillageHappeningRecord& InRecord) { return IsThis(InRecord) && !InRecord.Ending.IsNone(); });
			if (Done >= InHappening.MostPerDay || Tries >= InHappening.MostPerDay + TriesPerDay) return EHappeningBlock::Enough;
			const int32 Others = CountToday(InSave, InView.Day, [&InHappening, &Id](const FVillageHappeningRecord& InRecord)
			{
				const auto* Other = Find(InRecord.Happening);
				return Other && Other->Mark == InHappening.Mark && InRecord.Happening != Id && !InRecord.Ending.IsNone();
			});
			if (Others < InHappening.AfterOthers) return EHappeningBlock::AfterOthers;
			if (InHappening.ChancePerDay < 1.f && FRandomStream(Mix(InSeed, InView.Day, HashId(InHappening.Id) ^ ChanceSalt)).FRand() >= InHappening.ChancePerDay) return EHappeningBlock::NotToday;
		}
		else if (!bInAnyway)
		{
			if (InView.Day < InHappening.LeastDay) return EHappeningBlock::TooSoon;
			if (!IsDay(InSave, InSeed, InView.Day)) return EHappeningBlock::NotToday;
			if (CountToday(InSave, InView.Day, IsThis) >= TriesPerDay) return EHappeningBlock::Enough;
			const auto* Last = FindLast(InSave, [&IsThis, &InView](const FVillageHappeningRecord& InRecord) { return IsThis(InRecord) && !InRecord.Ending.IsNone() && InRecord.Day <= InView.Day; });
			if (Last && InView.Day - Last->Day < InHappening.RestDays) return EHappeningBlock::Resting;
			if (InView.Hour < InHappening.FromHour || InView.Hour >= InHappening.ToHour) return EHappeningBlock::WrongHour;
			if (!InHappening.Skies.IsEmpty() && !InHappening.Skies.Contains(InView.Sky)) return EHappeningBlock::WrongSky;
			const auto ToWell = FVector2D::Distance(InView.Farmer.GetValue(), InView.Well);
			if (ToWell < InHappening.LeastToWell || ToWell > InHappening.MostToWell) return EHappeningBlock::WrongPlace;
		}

		const auto bOffered = !InHappening.Offer.IsEmpty();
		if (!bInAnyway && bOffered) return EHappeningBlock::WaitsForFarmer;
		if (!bInAnyway && InView.QuietSeconds < InHappening.LeastQuiet) return EHappeningBlock::JustNow;
		if (!bInAnyway && InView.StillSeconds < InHappening.LeastStill) return EHappeningBlock::NotStill;

		OutCast = ChooseCast(InHappening, InFolk, InSave, InView, InSeed, bInAnyway);
		return OutCast.IsEmpty() ? EHappeningBlock::NobodyFits : EHappeningBlock::None;
	}

	const TCHAR* Describe(EHappeningBlock InBlock)
	{
		switch (InBlock)
		{
			case EHappeningBlock::None:        return TEXT("can happen now");
			case EHappeningBlock::FarmerAway:  return TEXT("the farmer is not near the village");
			case EHappeningBlock::FarmerBusy:  return TEXT("the farmer is busy");
			case EHappeningBlock::NoMark:      return TEXT("what it is about is not there");
			case EHappeningBlock::HasMark:     return TEXT("what it leaves behind is there already");
			case EHappeningBlock::WaitsForFarmer: return TEXT("begins when the farmer takes the offer");
			case EHappeningBlock::TooSoon:     return TEXT("too early in the game");
			case EHappeningBlock::NotToday:    return TEXT("a quiet day");
			case EHappeningBlock::Resting:     return TEXT("was there lately");
			case EHappeningBlock::Enough:      return TEXT("often enough today");
			case EHappeningBlock::AfterOthers: return TEXT("others come first");
			case EHappeningBlock::WrongHour:   return TEXT("the wrong hour");
			case EHappeningBlock::WrongSky:    return TEXT("the wrong weather");
			case EHappeningBlock::WrongPlace:  return TEXT("the farmer is too near the well or too far from it");
			case EHappeningBlock::NotStill:    return TEXT("the farmer does not stand still");
			case EHappeningBlock::JustNow:     return TEXT("too soon after the farmer came or after the last one");
			case EHappeningBlock::NobodyFits:  return TEXT("nobody near fits a role");
		}
		return TEXT("");
	}

	const FHappening* Choose(const FVillageCast& InFolk, const FVillageHappeningsSave& InSave, const FHappeningView& InView, int32 InSeed, TArray<int32>& OutCast)
	{
		struct FCandidate
		{
			const FHappening* Happening = nullptr;
			TArray<int32> Cast;
			int32 Weight = 1;
		};
		constexpr int32 NewWeight = 3;
		TArray<FCandidate> Candidates;
		auto bMarksOnly = false;
		for (const auto& Happening : GetBook())
		{
			FCandidate Candidate;
			if (WhyNot(Happening, InFolk, InSave, InView, InSeed, false, Candidate.Cast) != EHappeningBlock::None) continue;

			const auto bAroundMark = Happening.Mark != EVillageMark::None;
			if (bAroundMark && !bMarksOnly) Candidates.Reset();
			bMarksOnly |= bAroundMark;
			if (bMarksOnly && !bAroundMark) continue;

			Candidate.Happening = &Happening;
			const auto bNew = !InSave.Records.ContainsByPredicate([&Happening](const FVillageHappeningRecord& InRecord) { return InRecord.Happening == FName(Happening.Id); });
			if (bNew) Candidate.Weight = NewWeight;
			Candidates.Add(MoveTemp(Candidate));
		}
		if (Candidates.IsEmpty()) return nullptr;

		constexpr uint32 ChooseSalt = 0xC400E;
		int32 Total = 0;
		for (const auto& Candidate : Candidates) Total += Candidate.Weight;
		int32 Draw = FRandomStream(Mix(InSeed, InView.Day, HashCombine(ChooseSalt, GetTypeHash(InSave.Records.Num())))).RandHelper(Total);
		for (auto& Candidate : Candidates)
		{
			Draw -= Candidate.Weight;
			if (Draw >= 0) continue;
			OutCast = MoveTemp(Candidate.Cast);
			return Candidate.Happening;
		}
		return nullptr;
	}

	int32 PickTheme(const FHappening& InHappening, const FVillageHappeningsSave& InSave, int32 InSeed)
	{
		// Where each one was last, INDEX_NONE for never.
		TArray<int32> Last;
		Last.Init(INDEX_NONE, FMath::Max(1, InHappening.Themes));
		for (int32 Index = 0; Index < InSave.Records.Num(); ++Index)
		{
			const auto& Record = InSave.Records[Index];
			if (Record.Happening == FName(InHappening.Id) && Last.IsValidIndex(Record.Theme)) Last[Record.Theme] = Index;
		}
		const int32 Oldest = FMath::Min(Last);
		TArray<int32> Themes;
		for (int32 Theme = 0; Theme < Last.Num(); ++Theme) if (Last[Theme] == Oldest) Themes.Add(Theme);
		return Themes[FRandomStream(Mix(InSeed, InSave.Records.Num(), HashId(InHappening.Id))).RandHelper(Themes.Num())];
	}

	const FHappeningLine* PickLine(TConstArrayView<FHappeningLine> InLines, FName InHappening, FName InCue, int32 InTheme, const FVillagerPerson& InPerson,
		TConstArrayView<FName> InSaid, int32 InSeed)
	{
		TArray<const FHappeningLine*> Best;
		// How long ago the best ones were said. Never is the best.
		int32 BestPlace = MAX_int32;
		int32 BestScore = 0;
		for (const auto& Line : InLines)
		{
			if (FName(Line.Happening) != InHappening || FName(Line.Cue) != InCue) continue;
			if (Line.Theme != INDEX_NONE && Line.Theme != InTheme) continue;
			if (Line.Trait.IsSet() && !InPerson.Has(Line.Trait.GetValue())) continue;
			if (Line.Past.IsSet() && InPerson.Past != Line.Past.GetValue()) continue;

			const int32 Place = InSaid.FindLast(FName(Line.Id));
			const int32 Score = (Line.Trait.IsSet() ? 1 : 0) + (Line.Past.IsSet() ? 1 : 0);
			if (Place > BestPlace || (Place == BestPlace && Score < BestScore)) continue;
			if (Place < BestPlace || Score > BestScore) Best.Reset();
			BestPlace = Place;
			BestScore = Score;
			Best.Add(&Line);
		}
		return Best.IsEmpty() ? nullptr : Best[FRandomStream(InSeed).RandHelper(Best.Num())];
	}

	TArray<FName> GetSaid(const FVillageHappeningsSave& InSave)
	{
		TArray<FName> Said;
		for (const auto& Record : InSave.Records) Said.Append(Record.Said);
		return Said;
	}

	FText Format(const FText& InText, const FVillageCast& InFolk, TConstArrayView<int32> InCast, int32 InSpeaker)
	{
		const auto GetName = [&InFolk](int32 InVillager) { return InFolk.People.IsValidIndex(InVillager) ? InFolk.People[InVillager].Name : FText::GetEmpty(); };
		const auto GetRoleName = [&InCast, &GetName](int32 InRole) { return GetName(InCast.IsValidIndex(InRole) ? InCast[InRole] : INDEX_NONE); };
		FFormatNamedArguments Arguments;
		Arguments.Add(TEXT("Me"), GetName(InSpeaker));
		Arguments.Add(TEXT("First"), GetRoleName(0));
		Arguments.Add(TEXT("Second"), GetRoleName(1));
		Arguments.Add(TEXT("Third"), GetRoleName(2));
		return FText::Format(InText, Arguments);
	}

	TArray<FHappeningMemory> GetMemories(const FVillageHappeningsSave& InSave, int32 InVillager, int32 InDay)
	{
		TArray<FHappeningMemory> Memories;
		for (const auto& Record : InSave.Records)
		{
			// By the next morning the village has heard of it. Below zero after the clock was set back.
			const int32 DaysAgo = InDay - Record.Day;
			if (Record.Ending.IsNone() || DaysAgo < 1 || DaysAgo > RememberDays) continue;

			auto& Memory = Memories.AddDefaulted_GetRef();
			Memory.Happening = Record.Happening;
			Memory.Ending = Record.Ending;
			Memory.Theme = Record.Theme;
			Memory.Role = Record.Cast.Find(InVillager);
			Memory.Cast = Record.Cast;
		}
		Algo::Reverse(Memories);
		return Memories;
	}
}
