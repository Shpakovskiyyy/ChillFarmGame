#include "Quests.h"

FQuestProgress::FQuestProgress(int32 InTarget)
	: Target(FMath::Max(InTarget, 1))
{
}

void FQuestProgress::Advance(int32 InAmount)
{
	if (InAmount <= 0) return;
	Progress = FMath::Min(Progress + InAmount, Target);
}

bool FQuestProgress::IsComplete() const
{
	return Progress >= Target;
}

float FQuestProgress::Fraction() const
{
	return static_cast<float>(Progress) / static_cast<float>(Target);
}
