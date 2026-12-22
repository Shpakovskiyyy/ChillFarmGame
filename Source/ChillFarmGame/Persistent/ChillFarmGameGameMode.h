#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"

#include "ChillFarmGameGameMode.generated.h"

class AVillage;

UCLASS(MinimalAPI)
class AChillFarmGameGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AChillFarmGameGameMode();

protected:
	virtual void BeginPlay() override;
	virtual bool PlayerCanRestart_Implementation(APlayerController* Player) override;
	void BeginPlayDeferred();

	// The tile the farm is built around: the chosen farm site's centre, else the tile under the
	// PlayerStart. False when the map has neither.
	bool FindHomeTile(AController* InController, FIntPoint& OutTile) const;

	// Places the shipping bin, the seed stall and the bed near the home tile, unless the level already
	// has stations. The spots depend only on the map and the home tile, so they are the same after a load.
	void SpawnStations(const FIntPoint& InHome);

	// Puts up the villages of the current map, instead of the ones that stood before. After SpawnStations,
	// which does nothing when it finds a station: a village's stall is one too.
	void SpawnVillages();

private:
	bool bTerrainReady = false;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AVillage>> Villages;
};
