#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"

#include "ChillFarmGameGameMode.generated.h"

class ABridge;
class AFarmStation;
class AVillage;

UCLASS(MinimalAPI)
class AChillFarmGameGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AChillFarmGameGameMode();

	// The tile the farm is built around: the chosen farm site's centre, else the tile under the
	// PlayerStart. False when the map has neither.
	bool FindHomeTile(AController* InController, FIntPoint& OutTile) const;

protected:
	virtual void BeginPlay() override;
	virtual bool PlayerCanRestart_Implementation(APlayerController* Player) override;
	void BeginPlayDeferred();

	// Places the shipping bin, the seed stall and the bed near the home tile, unless the level already
	// has stations. The spots depend only on the map and the home tile, so they are the same after a load.
	void SpawnStations(const FIntPoint& InHome);

	// A saved farmer who stood where a station is now, moved to the nearest free tile.
	FTransform KeepOffStations(const FTransform& InPlayer) const;

	// Puts up the villages of the current map, instead of the ones that stood before. After SpawnStations,
	// which does nothing when it finds a station: a village's stall is one too.
	void SpawnVillages();

	// Puts up the old bridges of the current map, instead of the ones that stood before. Also after SpawnStations: their signs are stations.
	void SpawnBridges();

	// The market stall in the first village.
	void SpawnMarket();

private:
	bool bTerrainReady = false;

	// Every tile of the stations around the farm.
	TSet<FIntPoint> StationGround;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AVillage>> Villages;

	UPROPERTY(Transient)
	TArray<TObjectPtr<ABridge>> Bridges;

	UPROPERTY(Transient)
	TObjectPtr<AFarmStation> Market;
};
