#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "VillagePlan.h"
#include "VillagerPosts.h"

#include "Village.generated.h"

class AFarmStation;
class FTileGrid;
class USkeletalMeshComponent;
class UStaticMeshComponent;
struct FVillageBox;


// One village standing in the world: its buildings, its seed stall and its villagers.
//
// Spawned by the game mode from UVillageSubsystem's plan once the map is ready. Nothing here is saved: the
// plan follows from the seed, and where the villagers are follows from the day, the hour and the weather.
//
// Placeholder look: every building is a box with a door, the villagers are mannequins. The seed stall is an
// AFarmStation, so buying there is the same as at the farm's own stall. The other shops are closed for now.
UCLASS(NotPlaceable)
class CHILLFARMGAME_API AVillage : public AActor
{
	GENERATED_BODY()

public:
	AVillage();

	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// Puts up the buildings and the stall, and sends the villagers to where they are now.
	// In the home village, the one the player lives near, people can be talked to and the noticeboard is in use.
	void Build(const FVillagePlan& InPlan, bool bInHome = false);

	const FVillagePlan& GetPlan() const { return Plan; }
	AFarmStation* GetStall() const { return Stall; }
	// Both none outside the home village.
	AFarmStation* GetBoard() const { return Board; }
	AFarmStation* GetPerson(int32 InVillager) const { return People.IsValidIndex(InVillager) ? People[InVillager].Get() : nullptr; }

	// Where each villager is now, in villager order.
	TConstArrayView<FVillagerPost> GetPosts() const { return Posts; }

private:
	void AddBox(const FVillageBox& InBox, const FLinearColor& InColor);
	AFarmStation* SpawnStation(const FVillageBuilding& InBuilding, TFunctionRef<void(AFarmStation&)> InSetUp);
	void SpawnPeople();
	void UpdateVillagers();
	void MoveVillager(int32 InVillager, const FVillagerPost& InPost);

private:
	UPROPERTY(VisibleAnywhere, Category = "Village")
	TArray<TObjectPtr<USkeletalMeshComponent>> Villagers;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Boxes;

	UPROPERTY(Transient)
	TObjectPtr<AFarmStation> Stall;

	UPROPERTY(Transient)
	TObjectPtr<AFarmStation> Board;

	// What takes the clicks on each villager, in villager order.
	UPROPERTY(Transient)
	TArray<TObjectPtr<AFarmStation>> People;

	bool bHome = false;

	FVillagePlan Plan;
	TArray<FVillagerPost> Posts;
};
