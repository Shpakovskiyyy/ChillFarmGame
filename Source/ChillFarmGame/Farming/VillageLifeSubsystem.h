#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "VillageLife.h"

#include "VillageLifeSubsystem.generated.h"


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
	void Restore(const FVillageLife& InLife) { Life = InLife; }

private:
	UPROPERTY(Transient)
	FVillageLife Life;
};
