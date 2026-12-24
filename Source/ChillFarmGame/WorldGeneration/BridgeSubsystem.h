#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "BridgePlan.h"

#include "BridgeSubsystem.generated.h"

class FTileGrid;
class UTileWorldSubsystem;


// The old bridges of the live map and which of them are repaired. The places follow from the map (BridgePlan); only the
// repairs are saved. A repaired bridge opens the water under it for characters (ATileVisualGrid::SetOpenWater).
UCLASS()
class CHILLFARMGAME_API UBridgeSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	// Finds the bridges of a map as generated, before a save is applied and after the villages' plan: no bank stands on
	// their ground. Removes the trees and rocks from the banks. InReserved are the farm plots.
	void BuildPlan(const FTileGrid& InGrid, int32 InSeed, TConstArrayView<FIntPoint> InReserved = {});

	const TArray<FBridgeSite>& GetBridges() const { return Bridges; }
	bool IsRepaired(int32 InBridge) const { return Bridges.IsValidIndex(InBridge) && Repaired.Contains(Bridges[InBridge].First); }

	// False when there is no such bridge or it is repaired already.
	bool Repair(int32 InBridge);

	// The first bank of every repaired bridge, always in the same order.
	TArray<FIntPoint> GetRepaired() const;

	// From a save. Banks where no bridge of this map starts are dropped.
	void Restore(const TArray<FIntPoint>& InRepaired);

	// Known bridges in place of planned ones: the menu has only a piece of the map. Call it before they are built.
	// InRepaired are first banks.
	void Show(TArray<FBridgeSite> InBridges, const TArray<FIntPoint>& InRepaired);

public:
	// A repair or a load.
	FSimpleMulticastDelegate OnChanged;

private:
	void HandleWorldReset();
	void OpenWater() const;

private:
	TArray<FBridgeSite> Bridges;
	TSet<FIntPoint> Repaired;
	TWeakObjectPtr<UTileWorldSubsystem> TileWorld;
};
