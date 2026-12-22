#include "StationBank.h"

namespace
{
	// A station id is valid inside 0..StationRecipes::BankStationCount-1.
	bool IsValidBankStation(int32 InStation)
	{
		return InStation >= 0 && InStation < StationRecipes::BankStationCount;
	}
}

bool FStationBank::Start(int32 InStation, const FName& InRecipe, int32 InBatches, int32 InNow,
	TMap<FName, int32>& InOutStock)
{
	if (!IsValidBankStation(InStation)) return false;
	if (Jobs.Contains(InStation)) return false;
	if (InBatches < 1 || InBatches > StationRecipes::MaxBatchesPerStart) return false;

	const auto* Recipe = StationRecipes::Find(InRecipe);
	if (!Recipe) return false;

	// Everything or nothing (Crafting::Craft): the stock is checked before any change is made.
	if (InOutStock.FindRef(Recipe->Input) < Recipe->InputPerBatch * InBatches) return false;

	int32& Left = InOutStock.FindOrAdd(Recipe->Input);
	Left -= Recipe->InputPerBatch * InBatches;
	if (Left <= 0) InOutStock.Remove(Recipe->Input);

	Jobs.Add(InStation, FStationJob{ Recipe->Recipe, InBatches, InNow + Recipe->MinutesPerBatch * InBatches });
	return true;
}

bool FStationBank::IsReady(int32 InStation, int32 InNow) const
{
	const auto* Job = FindJob(InStation);
	return Job && InNow >= Job->ReadyAt;
}

int32 FStationBank::Remaining(int32 InStation, int32 InNow) const
{
	const auto* Job = FindJob(InStation);
	if (!Job) return 0;
	return FMath::Max(0, Job->ReadyAt - InNow);
}

int32 FStationBank::Collect(int32 InStation, int32 InNow, TMap<FName, int32>& InOutStock)
{
	const auto* Job = FindJob(InStation);
	if (!Job || InNow < Job->ReadyAt) return 0;

	// A job always carries a known recipe (Start checked it, and SetJobs only feeds loaded saves);
	// an unknown name here means the data was tampered with, so collect nothing.
	const auto* Recipe = StationRecipes::Find(Job->Recipe);
	if (!Recipe) return 0;

	const int32 Output = Recipe->OutputPerBatch * Job->Batches;
	InOutStock.FindOrAdd(Recipe->Output) += Output;
	Jobs.Remove(InStation);
	return Output;
}

const FStationJob* FStationBank::FindJob(int32 InStation) const
{
	return Jobs.Find(InStation);
}

void FStationBank::SetJobs(const TMap<int32, FStationJob>& InJobs)
{
	if (&InJobs == &Jobs) return;
	Jobs.Reset();
	for (const auto& Pair : InJobs) if (IsValidBankStation(Pair.Key)) Jobs.Add(Pair.Key, Pair.Value);
}

void FStationBankSave::Save(const FStationBank& InBank)
{
	const auto& BankJobs = InBank.GetJobs();
	Jobs.Reset();
	Jobs.Reserve(BankJobs.Num());
	for (const auto& Pair : BankJobs)
	{
		auto& Saved = Jobs.AddDefaulted_GetRef();
		Saved.Station = Pair.Key;
		Saved.Recipe = Pair.Value.Recipe;
		Saved.Batches = Pair.Value.Batches;
		Saved.ReadyAt = Pair.Value.ReadyAt;
	}
	Jobs.Sort([](const FSavedStationJob& A, const FSavedStationJob& B) { return A.Station < B.Station; });
}

void FStationBankSave::Load(FStationBank& InOutBank)
{
	TMap<int32, FStationJob> LoadedJobs;
	LoadedJobs.Reserve(Jobs.Num());
	for (const auto& Saved : Jobs)
	{
		auto& Job = LoadedJobs.Add(Saved.Station, FStationJob());
		Job.Recipe = Saved.Recipe;
		Job.Batches = Saved.Batches;
		Job.ReadyAt = Saved.ReadyAt;
	}
	InOutBank.SetJobs(LoadedJobs);
}
