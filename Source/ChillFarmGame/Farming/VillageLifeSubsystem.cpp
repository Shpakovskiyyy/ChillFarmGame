#include "VillageLifeSubsystem.h"


bool UVillageLifeSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UVillageLifeSubsystem::Restore(const FVillageLife& InLife)
{
	const int32 Residents = Life.Residents;
	Life = InLife;
	Life.Residents = Residents;
}

bool UVillageLifeSubsystem::TakeOffer(int32 InOffer)
{
	if (!Offers.IsValidIndex(InOffer)) return false;
	TakenOffer = InOffer;
	return true;
}

TOptional<int32> UVillageLifeSubsystem::ConsumeTakenOffer()
{
	const auto Taken = TakenOffer;
	TakenOffer.Reset();
	return Taken;
}
