#include "VillageLifeSubsystem.h"


bool UVillageLifeSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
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
