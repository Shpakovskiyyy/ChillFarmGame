#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"

#include "VillageHappeningRun.h"

#include "VillageStage.generated.h"

class AChillFarmGameCharacter;
class AChillFarmGamePlayerController;
class AVillage;
class UStaticMeshComponent;
class UVillageLifeSubsystem;


// Plays the happenings of the home village (VillageHappenings). It looks whether one can begin, tells the run what is
// true, and has the villagers, the farmer and the small things on the ground do what the run says.
//
// Only what is over goes into the save. A scene that is running ends when the clock jumps, a save is loaded or the
// farmer leaves, and the villagers walk back to their day.
UCLASS()
class CHILLFARMGAME_API UVillageStage : public UActorComponent
{
	GENERATED_BODY()

public:
	UVillageStage();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// Whether a villager plays in the scene that is running.
	bool Has(int32 InVillager) const { return Run.IsRunning() && Run.Has(InVillager); }
	const TOptional<FHappeningSpeech>& GetSpeech() const { return Run.GetSpeech(); }
	const FHappeningRun& GetRun() const { return Run; }
	// Where the hat, the purse or the flower lies.
	TOptional<FVector2D> GetPropPlace() const;
	double GetGroundZ(const FVector2D& InPlace) const;

	// Ends the scene at once. It comes to nothing.
	void StopScene();

	// Why a happening cannot begin now, None when it can. InAnyway is that of VillageHappenings::WhyNot.
	EHappeningBlock WhyNot(const FHappening& InHappening, bool bInAnyway, TArray<int32>& OutCast) const;
	void Begin(const FHappening& InHappening, TArray<int32> InCast);

private:
	// Where a role was sent. The way is looked up again only when what it leads to has moved.
	struct FActorTask
	{
		TOptional<FVector2D> Anchor;
		bool bSent = false;
	};

	struct FProp
	{
		EHappeningProp Kind = EHappeningProp::None;
		FVector2D Place = FVector2D::ZeroVector;
		// On its way with the wind, until FlySeconds are over.
		FVector2D From = FVector2D::ZeroVector;
		float FlySeconds = 0.f;
	};

	AVillage& GetVillage() const;
	AChillFarmGamePlayerController* GetController() const;
	AChillFarmGameCharacter* GetCharacter() const;
	UVillageLifeSubsystem* GetLife() const;
	int32 GetDay() const;

	FHappeningView MakeView() const;
	// With the weather, which only the choice needs.
	FHappeningView MakeStartView() const;
	bool CanWalkUp(int32 InVillager) const;
	void WatchFarmer(float InSeconds);
	void UpdateOffers();
	// What the farmer can begin themselves while nothing runs.
	void UpdateStandingOffers();
	void DoEffect(const FHappeningEffect& InEffect);
	void MoveCoins(int32 InAmount) const;
	void GiveOrders(const FHappeningView& InView);
	// What a role goes to. Unset for those who stay.
	TOptional<FVector2D> GetAnchor(const FHappeningAct& InAct, const FHappeningView& InView) const;
	bool Send(int32 InVillager, const FHappeningAct& InAct, const FVector2D& InAnchor, const FHappeningView& InView) const;
	void Finish();

	void KickFarmer(int32 InVillager);
	void TurnBody(float InSeconds);
	void DropProp(EHappeningProp InKind, const FVector2D& InPlace);
	void BlowProp(int32 InVillager);
	void MoveProp(float InSeconds);
	void RemoveProp();
	FVector2D FindFree(const FVector2D& InPlace) const;

private:
	FHappeningRun Run;
	// The step the tasks are for.
	const FHappeningStep* Step = nullptr;
	// In role order.
	TArray<FActorTask> Tasks;

	// Where the farmer has been in one spot, and for how long.
	FVector2D Spot = FVector2D::ZeroVector;
	float StillSeconds = 0.f;
	float QuietSeconds = 0.f;
	float SecondsToChoice = 0.f;

	struct FStandingOffer
	{
		const FHappening* Happening = nullptr;
		TArray<int32> Cast;
	};
	// In the order of the offers.
	TArray<FStandingOffer> StandingOffers;

	// Whether a villager can walk up to the farmer, until one of them stands on another tile.
	struct FWay
	{
		FIntPoint From = FIntPoint::NoneValue;
		FIntPoint To = FIntPoint::NoneValue;
		bool bNear = false;
	};
	mutable TMap<int32, FWay> Ways;

	FProp Prop;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> PropParts;
	int32 PropDay = 0;

	// How the farmer's body stands when nobody kicks it, while a stumble lasts.
	TOptional<FRotator> BodyRotation;
	float StumbleSeconds = 0.f;
};
