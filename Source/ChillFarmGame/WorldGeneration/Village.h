#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "VillagePlan.h"
#include "VillagerPosts.h"
#include "VillageWalk.h"

#include "Village.generated.h"

class AFarmStation;
class FTileGrid;
class UAnimSequence;
class USkeletalMeshComponent;
class UStaticMeshComponent;
struct FVillageBox;


// One village standing in the world: its buildings, its seed stall and its villagers.
//
// Spawned by the game mode from UVillageSubsystem's plan once the map is ready. Nothing here is saved: the
// plan follows from the seed, and where the villagers are follows from the day, the hour and the weather.
// They walk from one place to the next. When the clock is set instead of running on, they are simply there.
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

	// Where each villager is now, in villager order. On the way it is the tile they walk over.
	TConstArrayView<FVillagerPost> GetPosts() const { return Posts; }
	// Where a villager is going, or stays when they are there.
	FVillagerPost GetGoal(int32 InVillager) const { return States.IsValidIndex(InVillager) ? States[InVillager].Goal : FVillagerPost(); }

private:
	struct FVillagerState
	{
		FVillagerWalk Walk;
		// Where they last stayed, and where they stay next. The same while they are not walking.
		FVillagerPost Post;
		FVillagerPost Goal;
		double Yaw = 0.0;
		// The height of the ground, and where it was looked up.
		TOptional<FVector2D> GroundLocation;
		double GroundZ = 0.0;
		bool bShown = false;
		bool bWalkAnimation = false;
	};

private:
	void AddBox(const FVillageBox& InBox, const FLinearColor& InColor);
	AFarmStation* SpawnStation(const FVillageBuilding& InBuilding, TFunctionRef<void(AFarmStation&)> InSetUp);
	void SpawnPeople();
	// Looks at the clock and the weather, and sends villagers on their way. InSeconds have passed since the last look.
	void UpdateVillagers(float InSeconds);
	// Where a villager should be, or be heading.
	FVillagerPost ChooseGoal(int32 InVillager, int32 InDay, float InHour, bool bInRaining) const;
	// Puts a villager at a post at once.
	void SettleVillager(int32 InVillager, const FVillagerPost& InPost);
	void SendVillager(int32 InVillager, const FVillagerPost& InGoal);
	// Whether something was put in the way of a walking villager.
	bool IsWayBlocked(int32 InVillager) const;
	void MoveVillagers(float InSeconds, const TOptional<FVector2D>& InFarmer);
	void ShowVillager(int32 InVillager, bool bInShown, bool bInWalking);
	// Where someone at a post is: on its tile, or behind the door when they are indoors.
	FVector2D GetPostLocation(const FVillagerPost& InPost) const;
	double GetPostYaw(const FVillagerPost& InPost) const;

private:
	UPROPERTY(VisibleAnywhere, Category = "Village")
	TArray<TObjectPtr<USkeletalMeshComponent>> Villagers;

	// In villager order.
	UPROPERTY(Transient)
	TArray<TObjectPtr<UAnimSequence>> IdleAnimations;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UAnimSequence>> WalkAnimations;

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
	TArray<FVillagerState> States;

	// The clock at the last look, INDEX_NONE before the first one.
	int32 LastDay = INDEX_NONE;
	float LastHour = 0.f;
	float SecondsSinceLook = 0.f;
	float SecondsSinceMove = 0.f;
};
