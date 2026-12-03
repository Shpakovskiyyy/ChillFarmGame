#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "WindRules.h"
#include "WindSubsystem.generated.h"

class USkyLookData;
class UWeatherSubsystem;


// The wind while playing: WindRules eased towards the weather each frame, with the farmer's steps and
// tool swings as local puffs.
//
// It follows today's direction (UWeatherSubsystem) and the weather's wind speed from the sky's look
// (USkyLookData::WeatherLooks, the sky controller hands its look over). ASkyController writes it to
// MPC_Sky, where the clouds, the rain's slant and M_ToonProp's sway read it. Gameplay asks SampleAt.
//
// Nothing is saved: the wind is only for the eye and starts from the weather after a load.
UCLASS()
class CHILLFARMGAME_API UWindSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	// The look whose weather wind speeds to follow; the built-in palette until set.
	void SetLook(const USkyLookData* InLook);

	// Moves the wind on by InDeltaSeconds. Tick calls it; tests call it directly.
	void Advance(float InDeltaSeconds);

	// The wind at a world position, as a lean vector (WindRules::Sample).
	FVector2D SampleAt(const FVector& InLocation) const;

	// A tool was used at this world position: the plants around it rustle for a moment.
	void AddToolPuff(const FVector& InLocation);

	void AddPuff(const FWindPuff& InPuff);

	// The wind the weather asks for now: today's direction and the weather's speed (yaw 30, speed 1
	// before the weather knows its seed).
	FWindTarget GetTarget() const;

	const FWindState& GetState() const { return State; }
	const FWindTuning& GetTuning() const;

private:
	void UpdateStepPuff();
	void DrawDebug() const;

	TWeakObjectPtr<UWeatherSubsystem> Weather;
	TWeakObjectPtr<const USkyLookData> Look;
	FWindState State;
};
