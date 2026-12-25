#include "VillageHappeningRun.h"

#include "VillageChat.h"


void FHappeningRun::Start(const FHappening& InHappening, TArray<int32> InCast, int32 InTheme, int32 InSeed, TArray<FName> InSaid)
{
	*this = FHappeningRun();
	Happening = &InHappening;
	Cast = MoveTemp(InCast);
	Theme = InTheme;
	Seed = InSeed;
	SaidBefore = MoveTemp(InSaid);
	for (int32 Role = 0; Role < InHappening.Roles.Num(); ++Role)
	{
		auto& Act = Acts.AddDefaulted_GetRef();
		Act.Role = Role;
		Act.Move = EHappeningMove::OwnWay;
	}
	// Entered with the first Advance, which knows the people.
	Step = InHappening.Steps.IsEmpty() ? nullptr : &InHappening.Steps[0];
	StepSeconds = -1.f;
}

void FHappeningRun::Advance(float InSeconds, const FHappeningView& InView, const FVillageCast& InFolk)
{
	if (!Step || InView.bBusy) return;
	if (StepSeconds < 0.f)
	{
		Enter(Step->Id, InFolk);
		return;
	}
	StepSeconds += InSeconds;

	if (Speech.IsSet())
	{
		Speech->SecondsLeft -= InSeconds;
		if (Speech->SecondsLeft <= 0.f) SayNext(InFolk);
	}

	if (!Step->bWithoutFarmer)
	{
		const auto bNear = InView.Farmer.IsSet() && Cast.ContainsByPredicate([&InView](int32 InVillager)
		{
			return InView.Villagers.IsValidIndex(InVillager) && FVector2D::Distance(InView.Villagers[InVillager].Place, InView.Farmer.GetValue()) < LeaveDistance;
		});
		if (!bNear)
		{
			Stop();
			return;
		}
	}

	for (const auto& Exit : Step->Exits)
	{
		if (!IsTrue(Exit, InView)) continue;
		if (Exit.Next) Enter(Exit.Next, InFolk);
		else End(FName(Exit.Ending));
		return;
	}
	if (StepSeconds >= Step->Seconds) Stop();
}

bool FHappeningRun::Answer(int32 InOffer, const FVillageCast& InFolk)
{
	if (!Step || !Step->Offers.IsValidIndex(InOffer)) return false;
	Enter(Step->Offers[InOffer].Next, InFolk);
	return true;
}

const FHappeningAct* FHappeningRun::FindAct(int32 InVillager) const
{
	const int32 Role = Cast.Find(InVillager);
	return Step && Acts.IsValidIndex(Role) ? &Acts[Role] : nullptr;
}

FVillageHappeningRecord FHappeningRun::MakeRecord(int32 InDay) const
{
	FVillageHappeningRecord Record;
	Record.Happening = Happening ? FName(Happening->Id) : NAME_None;
	Record.Ending = Ending;
	Record.Day = InDay;
	Record.Theme = Theme;
	Record.Cast = Cast;
	Record.Said = Said;
	return Record;
}

void FHappeningRun::Enter(const TCHAR* InStep, const FVillageCast& InFolk)
{
	Step = Happening->FindStep(InStep);
	if (!ensureMsgf(Step, TEXT("%s has no step %s"), Happening->Id, InStep)) return;

	StepSeconds = 0.f;
	Effects.Append(Step->Effects);
	for (const auto& Act : Step->Acts) if (Acts.IsValidIndex(Act.Role)) Acts[Act.Role] = Act;
	NextCue = 0;
	SayNext(InFolk);
}

void FHappeningRun::End(FName InEnding)
{
	Step = nullptr;
	Speech.Reset();
	Ending = InEnding;
}

void FHappeningRun::SayNext(const FVillageCast& InFolk)
{
	Speech.Reset();
	while (Step->Cues.IsValidIndex(NextCue))
	{
		const auto& Cue = Step->Cues[NextCue++];
		const int32 Villager = Cast.IsValidIndex(Cue.Role) ? Cast[Cue.Role] : INDEX_NONE;
		if (!InFolk.People.IsValidIndex(Villager)) continue;

		auto Before = SaidBefore;
		Before.Append(Said);
		const auto LineSeed = static_cast<int32>(HashCombine(GetTypeHash(Seed), GetTypeHash(Said.Num())));
		const auto* Line = VillageHappenings::PickLine(VillageHappenings::GetLines(), FName(Happening->Id), FName(Cue.Line), Theme, InFolk.People[Villager], Before, LineSeed);
		if (!Line) continue;

		Said.Add(FName(Line->Id));
		const auto Text = VillageHappenings::Format(Line->Text, InFolk, Cast, Villager);
		Speech = FHappeningSpeech{ Villager, Text, VillageChat::GetSeconds(Text) };
		return;
	}
}

FVector2D FHappeningRun::GetPlace(int32 InRole, const FHappeningView& InView) const
{
	const int32 Villager = Cast.IsValidIndex(InRole) ? Cast[InRole] : INDEX_NONE;
	return InView.Villagers.IsValidIndex(Villager) ? InView.Villagers[Villager].Place : InView.Well;
}

bool FHappeningRun::IsTrue(const FHappeningExit& InExit, const FHappeningView& InView) const
{
	const auto GetFarmerDistance = [this, &InExit, &InView]()
	{
		return InView.Farmer.IsSet() ? FVector2D::Distance(InView.Farmer.GetValue(), GetPlace(InExit.Role, InView)) : MAX_dbl;
	};
	switch (InExit.When)
	{
		case EHappeningWhen::Said:   return !Speech.IsSet();
		case EHappeningWhen::Waited: return StepSeconds >= InExit.Seconds;
		case EHappeningWhen::Arrived:
			for (int32 Role = 0; Role < Cast.Num(); ++Role)
			{
				if (InExit.Role != INDEX_NONE && InExit.Role != Role) continue;
				if (!InView.Villagers.IsValidIndex(Cast[Role]) || !InView.Villagers[Cast[Role]].bThere) return false;
			}
			return true;
		case EHappeningWhen::FarmerNear:   return GetFarmerDistance() <= InExit.Distance;
		case EHappeningWhen::FarmerFar:    return GetFarmerDistance() > InExit.Distance;
		case EHappeningWhen::FarmerStill:  return GetFarmerDistance() <= InExit.Distance && FMath::Min(InView.StillSeconds, StepSeconds) >= InExit.Seconds;
		// The first moment is for whoever was just coming to a halt.
		case EHappeningWhen::FarmerMoves:  return StepSeconds > MoveGrace && InView.StillSeconds < StepSeconds - MoveGrace;
		case EHappeningWhen::FarmerRushes: return InView.bRunning && GetFarmerDistance() <= InExit.Distance;
		case EHappeningWhen::FarmerOnProp:
			return InView.Farmer.IsSet() && InView.Prop.IsSet() && FVector2D::Distance(InView.Farmer.GetValue(), InView.Prop.GetValue()) <= InExit.Distance;
	}
	return false;
}
