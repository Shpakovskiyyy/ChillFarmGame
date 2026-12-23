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
// Only groups near the farmer exist, within a budget. They appear and leave where the camera does not look,
// except on a world seen for the first time (a load, a night slept through, a clock set by hand). Which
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
	// Game-thread time of the last tick, in milliseconds.
	float GetLastTickMs() const { return LastTickMs; }

private:
	struct FGroup
	{
		FFaunaGroupPlan Plan;
		FFaunaGroupSim Sim;
		TWeakObjectPtr<AFaunaGroupActor> Actor;
		TileTerrain::FSurfacePatch Ground;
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
	bool Add(const FFrame& InFrame, const FFaunaGroupPlan& InPlan, const FIntPoint& InSpot, int32 InLeg, bool bInBrought);
	void RemoveAt(int32 InIndex);
	void ShowGroup(const FFrame& InFrame, FGroup& InOutGroup, float InDeltaSeconds);
	double GetGroundZ(const FFrame& InFrame, const TileTerrain::FSurfacePatch& InPatch, const FVector2D& InPosition) const;
	UMaterialInstanceDynamic* GetMaterial(const FLinearColor& InColor);

private:
	// One material for each colour, shared by every animal.
	UPROPERTY(Transient)
	TMap<uint32, TObjectPtr<UMaterialInstanceDynamic>> Materials;

	TArray<TUniquePtr<FGroup>> Groups;
	// Today's groups of the cells that have been looked at; unset where there is none.
	TMap<FFaunaKey, TOptional<FFaunaGroupPlan>> Plans;
	// A frightened group that was taken away stays away until this world time.
	TMap<FFaunaKey, double> Shy;

	uint32 MapVersion = 0;
	int32 Day = 0;
	float Hour = 0.f;
	float SettleSeconds = 0.f;
	float SinceStreaming = 0.f;
	float LastTickMs = 0.f;
	int32 NextBroughtId = 0;
	bool bFirstSight = true;
};
