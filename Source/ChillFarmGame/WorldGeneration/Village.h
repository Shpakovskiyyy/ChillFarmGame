#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "VillageDays.h"
#include "VillagePeople.h"
#include "VillagePlan.h"
#include "VillagerPosts.h"
#include "VillageWalk.h"

#include "Village.generated.h"

class AFarmStation;
class FTileGrid;
class UAnimSequence;
class UInstancedStaticMeshComponent;
class USkeletalMeshComponent;
class UStaticMeshComponent;
class UVillageStage;
struct FVillageBox;
struct FVillageChatLine;
struct FVillagerMoment;


// What a villager is saying aloud now.
struct FVillageSpeech
{
	int32 Villager = INDEX_NONE;
	FText Text;
	float SecondsLeft = 0.f;
};


// One village standing in the world: its buildings, its seed stall and its villagers.
//
// Spawned by the game mode from UVillageSubsystem's plan once the map is ready. Nothing here is saved: the
// plan follows from the seed, and where the villagers are follows from the day, the hour and the weather.
// They walk from one place to the next. When the clock is set instead of running on, they are simply there.
// Those who meet stop for a chat, and they call out to the farmer who comes by (VillageChat). That happens only
// where the farmer can hear it.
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

	// Villagers at a place this is true for are not shown. The main menu keeps them out of its farmer's way with it.
	// To be set before Build.
	void SetKeptFree(TFunction<bool(const FVector2D&)> InIsKeptFree) { IsKeptFree = MoveTemp(InIsKeptFree); }

	const FVillagePlan& GetPlan() const { return Plan; }
	AFarmStation* GetStall() const { return Stall; }
	// Both none outside the home village.
	AFarmStation* GetBoard() const { return Board; }
	AFarmStation* GetPerson(int32 InVillager) const { return People.IsValidIndex(InVillager) ? People[InVillager].Get() : nullptr; }

	// Where each villager is now, in villager order. On the way it is the tile they walk over.
	TConstArrayView<FVillagerPost> GetPosts() const { return Posts; }
	// Where a villager is going, or stays when they are there.
	FVillagerPost GetGoal(int32 InVillager) const { return States.IsValidIndex(InVillager) ? States[InVillager].Goal : FVillagerPost(); }

	// The people, their plans for today and the places those lead to.
	const FVillageCast& GetFolk() const { return Folk; }
	const FVillageDay& GetToday() const { return Today; }
	const FVillageSpots& GetSpots() const { return Spots; }
	int32 GetPlanSeed() const { return PlanSeed.Get(0); }

	// What is being said now, for the screen.
	TArray<FVillageSpeech> GetSpeeches() const;
	FVector GetHeadLocation(int32 InVillager) const;
	// The farmer has something to say: ends the chat a villager is in, and starts no other for a while.
	void StopTalk(int32 InVillager);
	// Since the village was built, for the report.
	int32 GetChatCount() const { return ChatCount; }
	int32 GetCallCount() const { return CallCount; }

	// Plays the village's happenings. Null outside the home village and behind the main menu.
	UVillageStage* GetStage() const { return Stage; }

	// For the stage (VillageActing.cpp). A directed villager follows no plan and stops for nobody until they are
	// released; then they go back to their day from where they are.
	int32 GetVillagerCount() const { return States.Num(); }
	FVector2D GetLocationOf(int32 InVillager) const { return States[InVillager].Walk.GetLocation(); }
	bool IsOutside(int32 InVillager) const { return States[InVillager].bShown; }
	bool IsUnderWay(int32 InVillager) const { return States[InVillager].Walk.IsWalking(); }
	// Outside, not in a talk and not in a doorway.
	bool CanAct(int32 InVillager) const;
	// Sends them to a place, past InVia when it is set. False when there is no way, and then they stay where they are.
	// Nor is there one when it is a long way round, by the next bridge, unless bInFar.
	bool Direct(int32 InVillager, const FVector2D& InTo, bool bInRun, const TOptional<FVector2D>& InVia = {}, bool bInFar = false);
	// Whether they could walk to a tile without a long way round.
	bool IsNearOnFoot(int32 InVillager, const FIntPoint& InTile) const;
	void Hold(int32 InVillager);
	void LookTo(int32 InVillager, const FVector2D& InPlace);
	void Release(int32 InVillager);
	// A short lean forward: a pat, a push or a bow.
	void Nudge(int32 InVillager);
	// The tile before a villager's own door.
	FIntPoint GetHomeDoor(int32 InVillager) const;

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
		bool bRunAnimation = false;
		// No talk before this time of the world.
		double QuietUntil = 0.0;
		// The last day they called out to the farmer.
		int32 CalledDay = INDEX_NONE;
		// By the stage.
		bool bDirected = false;
		bool bRun = false;
		TOptional<FVector2D> LookAt;
		float NudgeSeconds = 0.f;
	};

	// A chat of two, or a call to the farmer when Second is INDEX_NONE.
	struct FVillageTalk
	{
		int32 First = INDEX_NONE;
		int32 Second = INDEX_NONE;
		// What is still to be said. The first one is being said now.
		TArray<FVillageSpeech> Speeches;

		bool IsCall() const { return Second == INDEX_NONE; }
		bool Has(int32 InVillager) const { return First == InVillager || Second == InVillager; }
	};

private:
	UStaticMeshComponent* AddMesh(UStaticMesh* InMesh, const FTransform& InTransform);
	void AddBox(const FVillageBox& InBox, const FLinearColor& InColor);
	// Part of the village, so unlike the farm's fences nobody picks them up and no save keeps them.
	void AddFences();
	void PlantGardens(int32 InDay);
	void AddTree();
	AFarmStation* SpawnStation(const FVillageBuilding& InBuilding, TFunctionRef<void(AFarmStation&)> InSetUp);
	void SpawnPeople();
	// The figures of the people a town has more than a village.
	void AddVillagers(int32 InCount);
	void SetUpVillager(USkeletalMeshComponent& InMesh, UAnimSequence* InIdle);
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
	// Once the village stands.
	void OpenStage();
	float GetPace(int32 InVillager) const;
	// Degrees a villager leans forward, so long before the end of a nudge.
	static double GetLean(float InNudgeSeconds);
	// Where someone at a post is: on its tile, or behind the door when they are indoors.
	FVector2D GetPostLocation(const FVillagerPost& InPost) const;
	double GetPostYaw(const FVillagerPost& InPost) const;

	// Makes the plans of a day. False when there are the same ones already.
	bool PlanDay(int32 InDay);
	FVillagerPost GetPlannedPost(int32 InVillager, float InHour, bool bInRaining) const;

	const FVillageTalk* FindTalk(int32 InVillager) const;
	// Whom a villager is turned to: the other one of a chat, the friend they spend their free time with or the one whose
	// shop they are in.
	int32 GetCompanion(int32 InVillager) const;
	void AdvanceTalks(float InSeconds);
	// Looks for two who can chat, and for somebody who can call out to the farmer.
	void StartTalks(const FVector2D& InFarmer);
	bool CanChat(int32 InVillager) const;
	bool CanMeet(int32 InVillager, int32 InOther) const;
	void StartChat(int32 InVillager, int32 InOther);
	void StartCall(int32 InVillager);
	FVillagerMoment MakeMoment(int32 InVillager) const;
	// Null when there is nothing to say. Remembers the line.
	const FVillageChatLine* PickLine(const FVillagerMoment& InMoment, int32 InOther);

private:
	TFunction<bool(const FVector2D&)> IsKeptFree;

	UPROPERTY(VisibleAnywhere, Category = "Village")
	TArray<TObjectPtr<USkeletalMeshComponent>> Villagers;

	// In villager order.
	UPROPERTY(Transient)
	TArray<TObjectPtr<UAnimSequence>> IdleAnimations;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UAnimSequence>> WalkAnimations;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UAnimSequence>> RunAnimations;

	UPROPERTY(Transient)
	TObjectPtr<UVillageStage> Stage;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Boxes;

	// One for each piece fences are made of.
	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> Fences;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> TreeMesh;

	// By the crop's mesh, emptied and filled again every day.
	UPROPERTY(Transient)
	TMap<TObjectPtr<UStaticMesh>, TObjectPtr<UInstancedStaticMeshComponent>> Gardens;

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

	// What the plans were made from, unset before the first ones.
	TOptional<int32> PlanSeed;
	FVillageCast Folk;
	FVillageDay Today;
	FVillageSpots Spots;

	TArray<FVillageTalk> Talks;
	// When two may chat again, by the lower and the higher number.
	TMap<FIntPoint, double> NextChat;
	double NextCall = 0.0;
	// The ids of the last lines, the newest last.
	TArray<FName> RecentLines;
	int32 ChatCount = 0;
	int32 CallCount = 0;

	float SecondsSinceLook = 0.f;
	float SecondsSinceMove = 0.f;
};
