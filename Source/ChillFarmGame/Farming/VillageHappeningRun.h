#pragma once

#include "CoreMinimal.h"

#include "VillageHappenings.h"


// What is being said in a happening now.
struct FHappeningSpeech
{
	int32 Villager = INDEX_NONE;
	FText Text;
	float SecondsLeft = 0.f;
};

// One happening while it runs. It is told what is true, and tells what everybody should do; it knows nothing of actors,
// tiles or the world. Every step either finds an exit or runs out of time, so it always ends.
class CHILLFARMGAME_API FHappeningRun
{
public:
	// InSaid are the lines of before, which are not said again soon.
	void Start(const FHappening& InHappening, TArray<int32> InCast, int32 InTheme, int32 InSeed, TArray<FName> InSaid);

	// Nothing moves on while the farmer is busy.
	void Advance(float InSeconds, const FHappeningView& InView, const FVillageCast& InFolk);

	// The farmer took an offer of the step, by its place in it. False when it is not there.
	bool Answer(int32 InOffer, const FVillageCast& InFolk);

	// Comes to nothing.
	void Stop() { End(NAME_None); }

	bool IsRunning() const { return Step != nullptr; }
	const FHappening* GetHappening() const { return Happening; }
	// Null when it is over.
	const FHappeningStep* GetStep() const { return Step; }
	TConstArrayView<int32> GetCast() const { return Cast; }
	bool Has(int32 InVillager) const { return Cast.Contains(InVillager); }

	// What a villager does now. Null when they are not in it.
	const FHappeningAct* FindAct(int32 InVillager) const;
	const TOptional<FHappeningSpeech>& GetSpeech() const { return Speech; }
	// What is to be done, once.
	TArray<FHappeningEffect> TakeEffects() { return MoveTemp(Effects); }

	// For the save, once it is over.
	FVillageHappeningRecord MakeRecord(int32 InDay) const;

private:
	void Enter(const TCHAR* InStep, const FVillageCast& InFolk);
	void End(FName InEnding);
	void SayNext(const FVillageCast& InFolk);
	bool IsTrue(const FHappeningExit& InExit, const FHappeningView& InView) const;
	// Where the villager with a role is, or the well without one.
	FVector2D GetPlace(int32 InRole, const FHappeningView& InView) const;

private:
	// Beyond this from everybody in it, the farmer has left.
	static inline constexpr double LeaveDistance = 3500.0;
	// Seconds into a step before a move of the farmer counts.
	static inline constexpr float MoveGrace = 1.f;

	const FHappening* Happening = nullptr;
	const FHappeningStep* Step = nullptr;
	TArray<int32> Cast;
	int32 Theme = 0;
	int32 Seed = 0;
	FName Ending;

	// In role order.
	TArray<FHappeningAct> Acts;
	TArray<FHappeningEffect> Effects;
	TOptional<FHappeningSpeech> Speech;
	int32 NextCue = 0;
	float StepSeconds = 0.f;

	// Before this happening and in it, the newest last.
	TArray<FName> SaidBefore;
	TArray<FName> Said;
};
