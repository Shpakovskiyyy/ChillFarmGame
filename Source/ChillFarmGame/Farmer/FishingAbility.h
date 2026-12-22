#pragma once

#include "CoreMinimal.h"

#include "FarmerAbility.h"
#include "FishingCast.h"

#include "FishingAbility.generated.h"

class AFishingFloat;
class UFishType;


// Something that happened to a cast, for the player to hear about.
enum class EFishingNews : uint8
{
	Bite,
	GotAway,
	PulledIn,
	Caught,
};

struct FFishingNews
{
	EFishingNews Kind = EFishingNews::Bite;

	// For a catch.
	const UFishType* Fish = nullptr;
	int32 Cm = 0;
	bool bBiggest = false;
	bool bTrophy = false;
	bool bLevelUp = false;
};
DECLARE_MULTICAST_DELEGATE_OneParam(FOnFishingNews, const FFishingNews&);


// Whether the rod could be cast.
enum class EFishingStart : uint8
{
	Cast,
	NotWater,
	// None of the fish lives at this shore.
	NoFish,
	TooTired,
	// No ability system or body, or a line is out already.
	Failed,
};


// Fishing with the rod. Active from the cast until the line is in again, so unlike the farm actions it takes
// time. The cast takes the energy once, however long the wait is. Walking off, another tool and the night pull
// the line in.
UCLASS()
class CHILLFARMGAME_API UFishingAbility : public UFarmerAbility
{
	GENERATED_BODY()

public:
	UFishingAbility();

	static inline constexpr int32 XpPerFish = 3;

	// Null when the farmer has no ability system or was not given the rod.
	static UFishingAbility* Find(const UFarmerComponent& InFarmer);

	// Casts onto a water tile. The caller checks the reach. Which of the fish bite follows from the biome of the
	// tile the farmer stands on.
	EFishingStart StartCast(const FIntPoint& InTile, TConstArrayView<const UFishType*> InFish);

	// The use button while the line is out. Returns false when it is not. The rolls choose the fish and its size.
	bool Press(float InFishRoll01, float InSizeRoll01);

	// Lets time pass for the line. A timer does it; specs call it themselves with their own rolls.
	void Step(float InSeconds, float InRoll01);

	const FFishingCast& GetLine() const { return Line; }

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

public:
	FOnFishingNews OnNews;

protected:
	virtual float GetEnergyCost(const UFarmerComponent& InFarmer) const override;

private:
	void HandleTimer();
	// The farmer walked off, took another tool or went to bed.
	bool HasLeft() const;
	void Finish();
	void Tell(const FFishingNews& InNews) const { OnNews.Broadcast(InNews); }

private:
	FFishingCast Line;
	FIntPoint Target = FIntPoint::ZeroValue;

	// The fish that live here and how often each bites.
	UPROPERTY(Transient)
	TArray<TObjectPtr<const UFishType>> Fish;
	TArray<int32> Weights;

	FVector CastFrom = FVector::ZeroVector;
	int32 CastDay = 0;
	FTimerHandle Timer;
	TWeakObjectPtr<AFishingFloat> Float;
};
