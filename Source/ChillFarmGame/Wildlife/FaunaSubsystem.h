#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "FaunaGroupSim.h"
#include "FaunaView.h"
#include "TileTerrain.h"

#include "FaunaSubsystem.generated.h"

class AChillFarmGameCharacter;
class AFaunaGroupActor;
class UMaterialInstanceDynamic;


// The wild animals around the farmer. It needs nothing from the game mode or the save: it starts with the
// world and does nothing until there is a generated map, a world seed and a farmer.
//
// Only groups near the farmer exist, within a budget: the nearest first, and unseen farther ones make way.
// They appear and leave where the camera does not look, except on a world seen for the first time (a load,
// a clock set by hand). A night passing changes nothing that is in front of the player. Which
// groups there are comes from FaunaPlaces; what they do from FFaunaGroupSim; the shapes are AFaunaGroupActor.
// "CFG.Wildlife.*" are its debug commands (FaunaDebug.cpp).
UCLASS()
class CHILLFARMGAME_API UFaunaSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	// The most that exist at once.
	static inline constexpr int32 MaxGroups = 10;
	static inline constexpr int32 MaxAnimals = 40;

	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

public:
	// One line about each group that is about, the nearest first.
	TArray<FString> Describe() const;
	// Puts a group of a species in front of the farmer, whatever the hour. False when no ground near suits it.
	bool Bring(int32 InSpecies);
	// Puts the farmer near where a group of the species lives today. False when the map has none.
	bool GoTo(int32 InSpecies);
	// Scares everything that is about, from where the farmer stands.
	void ScareAll();
	// Takes everything away; it comes back as if the world were seen for the first time.
	void Clear();

	int32 NumGroups() const { return Groups.Num(); }
	int32 NumAnimals() const;
	// How many of them the camera looks at.
	int32 NumAnimalsInView() const;
	// Game-thread time of the last tick, in milliseconds.
	float GetLastTickMs() const { return LastTickMs; }
	// The costliest tick since this was last asked.
	float TakeWorstTickMs();

private:
	struct FGroup
	{
		FFaunaGroupPlan Plan;
		FFaunaGroupSim Sim;
		TWeakObjectPtr<AFaunaGroupActor> Actor;
		int32 Leg = 0;
		// Seconds the far ones have waited for their next step.
		float Waiting = 0.f;
		int32 ScaresSeen = 0;
		bool bBrought = false;
	};

	// What a tick works with.
	struct FFrame
	{
		const FTileGrid& Grid;
		AChillFarmGameCharacter& Farmer;
		FFaunaViewpoint View;
		FFaunaMoment Moment;
		FVector FarmerAt;
		EFarmerPace Pace;
		int32 Seed;
	};

	TOptional<FFrame> MakeFrame() const;
	bool IsManMade(const FIntPoint& InTile) const;
	void UpdateGroups(const FFrame& InFrame);
	void RemoveUnseen(const FFrame& InFrame);
	void FindPlans(const FFrame& InFrame);
	void AddNearest(const FFrame& InFrame);
	FIntPoint FindSpot(const FFaunaGround& InGround, const FFaunaGroupPlan& InPlan, int32 InDay, int32 InLeg);
	bool MakeRoom(const FFrame& InFrame, double InDistance, int32 InCount);
	bool Add(const FFrame& InFrame, const FFaunaGroupPlan& InPlan, const FIntPoint& InSpot, int32 InLeg, bool bInBrought);
	void RemoveAt(int32 InIndex);
	void ShowGroup(const FFrame& InFrame, FGroup& InOutGroup, float InDeltaSeconds);
	double GetGroundZ(const FFrame& InFrame, const FVector2D& InPosition);
	// Adds the shapes of one more member, if any is still without.
	bool BuildBody(const FFrame& InFrame, FGroup& InOutGroup);
	UMaterialInstanceDynamic* GetMaterial(const FLinearColor& InColor);

private:
	// One material for each colour, shared by every animal.
	UPROPERTY(Transient)
	TMap<uint32, TObjectPtr<UMaterialInstanceDynamic>> Materials;

	TArray<TUniquePtr<FGroup>> Groups;
	// The ground's height under the animals, worked out a small square of tiles at a time and kept.
	TMap<FIntPoint, TileTerrain::FSurfacePatch> GroundBlocks;
	// Today's groups of the cells that have been looked at; unset where there is none.
	TMap<FFaunaKey, TOptional<FFaunaGroupPlan>> Plans;
	// Where a planned group is on a stretch of the day: the stretch and the tile, searched for once.
	TMap<FFaunaKey, TPair<int32, FIntPoint>> Spots;
	// A frightened group that was taken away stays away until this world time.
	TMap<FFaunaKey, double> Shy;

	uint32 MapVersion = 0;
	int32 Day = 0;
	float Hour = 0.f;
	float SettleSeconds = 0.f;
	float SinceStreaming = 0.f;
	float LastTickMs = 0.f;
	float WorstTickMs = 0.f;
	int32 NextBroughtId = 0;
	bool bFirstSight = true;
};
