#pragma once

// A temporary game world with a farmer in it, for specs that need the ability system: it wants an owner
// actor and a world whose time passes. Lives as long as this object.
//
//   FFarmerTestWorld Test;
//   Test.Farmer->ApplyEffect(...);
//   Test.Advance(10.f);
//
// The farmer sits on a plain actor instead of the player controller, which would want a viewport and a HUD.
// Do not run the day cycle's StartNextDay here: the new morning autosaves over the default slot.

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "FarmerAttributeSet.h"
#include "FarmerComponent.h"

#include "AbilitySystemComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"


class FFarmerTestWorld
{
public:
	FFarmerTestWorld()
		: FrameBefore(GFrameCounter)
	{
		World = UWorld::CreateWorld(EWorldType::Game, false);
		GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
		World->InitializeActorsForPlay(FURL());
		World->BeginPlay();
		// A game mode starts play for the actors. There is none here, and without this no BeginPlay ever runs.
		World->GetWorldSettings()->NotifyBeginPlay();

		Actor = World->SpawnActor<AActor>();
		// Before the ability system: it looks for its actor's sets when it is registered.
		NewObject<UFarmerAttributeSet>(Actor, TEXT("FarmerAttributes"));
		AbilitySystem = NewObject<UAbilitySystemComponent>(Actor, TEXT("AbilitySystem"));
		AbilitySystem->RegisterComponent();
		Farmer = NewObject<UFarmerComponent>(Actor, TEXT("Farmer"));
		Farmer->RegisterComponent();
	}

	~FFarmerTestWorld()
	{
		World->EndPlay(EEndPlayReason::Quit);
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
		GFrameCounter = FrameBefore;
	}

	UE_NONCOPYABLE(FFarmerTestWorld)

	// Lets this much time pass, in steps short enough that the world does not cut them.
	void Advance(float InSeconds)
	{
		constexpr float Step = 0.1f;
		for (float Left = InSeconds; Left > UE_KINDA_SMALL_NUMBER; Left -= Step)
		{
			World->Tick(LEVELTICK_All, FMath::Min(Left, Step));
			// Timers run once per frame number.
			++GFrameCounter;
		}
	}

	UWorld* World = nullptr;
	AActor* Actor = nullptr;
	UAbilitySystemComponent* AbilitySystem = nullptr;
	UFarmerComponent* Farmer = nullptr;

private:
	uint64 FrameBefore = 0;
};

#endif // WITH_DEV_AUTOMATION_TESTS
