#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "VillageLife.h"

#include "VillageLifeSubsystem.generated.h"


// Something the farmer can do in a happening, on the wheel of one villager.
struct FVillageOffer
{
	int32 Villager = INDEX_NONE;
	FText Label;
	FText Description;
	bool bEnabled = true;
};

// Holds a world's FVillageLife. The village's stations change it, the save copies it.
UCLASS()
class CHILLFARMGAME_API UVillageLifeSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	const FVillageLife& GetLife() const { return Life; }
	FVillageLife& Change() { return Life; }

	// From a save game.
	void Restore(const FVillageLife& InLife);

	// How many people live in the village near the farm, once the map is known (VillagePosts::GetVillagerCount).
	void SetResidents(int32 InCount) { Life.Residents = InCount; }

	// The offers of the happening that is running (UVillageStage), and which one the farmer took. Not saved, like the
	// happening itself.
	void SetOffers(TArray<FVillageOffer> InOffers) { Offers = MoveTemp(InOffers); }
	TConstArrayView<FVillageOffer> GetOffers() const { return Offers; }
	bool TakeOffer(int32 InOffer);
	TOptional<int32> ConsumeTakenOffer();

private:
	UPROPERTY(Transient)
	FVillageLife Life;

	TArray<FVillageOffer> Offers;
	TOptional<int32> TakenOffer;
};
