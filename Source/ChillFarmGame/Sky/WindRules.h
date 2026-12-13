#pragma once

#include "CoreMinimal.h"
#include "WindRules.generated.h"

struct FWeatherLook;


// How the wind looks and how strong it gets (Project Settings > Game > Wind, UWindSettings).
//
// Leans are shares of a plant's height: 0.05 bends the tip of a 1 m tuft 5 cm sideways. A mesh's own
// response (WindResponse on its resource type, decoration layer or crop, 0..1) scales its motion.
// Tall trees use the lean to push the crown and branch ends downwind with a small wobble.
USTRUCT(BlueprintType)
struct CHILLFARMGAME_API FWindTuning
{
	GENERATED_BODY()

	// The steady lean never reaches this, however hard the weather blows. The one knob for "how windy
	// does the farm look".
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lean", meta = (ClampMin = "0", ClampMax = "0.5"))
	float MaxLean = 0.12f;

	// How quickly the lean approaches MaxLean as the wind speed grows: MaxLean * (1 - exp(-speed * this)).
	// Wind speeds are the weather's (FWeatherLook::WindSpeed: clear 0.8, storm 3).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lean", meta = (ClampMin = "0.01"))
	float LeanPerSpeed = 0.45f;

	// Size of one gust patch, in cm. Gusts are low-frequency noise drifting downwind, so they roll over
	// a field as waves.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gusts", meta = (ClampMin = "100", Units = "cm"))
	float GustSize = 900.f;

	// How fast gusts travel per unit of wind speed, in cm/s.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gusts", meta = (ClampMin = "0"))
	float GustSpeedPerWind = 300.f;

	// A gust at its peak adds this share of the steady lean.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gusts", meta = (ClampMin = "0", ClampMax = "2"))
	float GustLean = 0.6f;

	// Plants rock back and forth around their lean by this share of it (more inside a gust).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sway", meta = (ClampMin = "0", ClampMax = "1"))
	float SwayShare = 0.35f;

	// Rocks per second at wind speed 1; a little faster in stronger wind.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sway", meta = (ClampMin = "0.05", Units = "Hz"))
	float SwayFrequency = 0.6f;

	// Distance between plants rocking the same way, along the wind, in cm. Gives the rocking a
	// travelling wave instead of every plant in step.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sway", meta = (ClampMin = "50", Units = "cm"))
	float SwayWavelength = 700.f;

	// Small fast trembling of leaves and blade tips, as a share of height.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sway", meta = (ClampMin = "0", ClampMax = "0.1"))
	float FlutterAmount = 0.012f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sway", meta = (ClampMin = "0.1", Units = "Hz"))
	float FlutterFrequency = 3.f;

	// The wind's direction drifts this far either side of the day's direction, over about WanderSeconds.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Direction", meta = (ClampMin = "0", ClampMax = "90", Units = "Degrees"))
	float WanderDegrees = 12.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Direction", meta = (ClampMin = "1", Units = "s"))
	float WanderSeconds = 90.f;

	// Lulls: the wind slowly drops to (1 - LullDepth) of its strength and picks up again, over about
	// LullSeconds. Lulls only calm it; they never blow harder than the day's wind.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Direction", meta = (ClampMin = "0", ClampMax = "0.9"))
	float LullDepth = 0.35f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Direction", meta = (ClampMin = "1", Units = "s"))
	float LullSeconds = 150.f;

	// How long the wind takes to follow a change of weather or of day (to about two thirds of the way).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Direction", meta = (ClampMin = "0.1", Units = "s"))
	float EaseSeconds = 4.f;

	// The farmer walking parts the plants around their feet, in cm and lean at full walking speed.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puffs", meta = (ClampMin = "0", Units = "cm"))
	float StepPuffRadius = 130.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puffs", meta = (ClampMin = "0", ClampMax = "1"))
	float StepPuffLean = 0.22f;

	// Walking speed (cm/s) that gives the full step puff; slower steps part the plants less.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puffs", meta = (ClampMin = "1", Units = "CentimetersPerSecond"))
	float StepPuffFullSpeed = 450.f;

	// A tool used on a tile rustles the plants around it for a moment.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puffs", meta = (ClampMin = "0", Units = "cm"))
	float ToolPuffRadius = 170.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puffs", meta = (ClampMin = "0", ClampMax = "1"))
	float ToolPuffLean = 0.3f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puffs", meta = (ClampMin = "0.05", Units = "s"))
	float ToolPuffSeconds = 0.8f;
};


// A small local push of air, after God of War's wind motors and Ghost of Tsushima's vorticles: a
// disc that pushes outward from its centre, along a direction and/or round it. Their pushes add up.
struct FWindPuff
{
	FVector2D Center = FVector2D::ZeroVector;
	float Radius = 100.f;

	// Lean at the centre at full strength, a share of height like the steady lean.
	float Lean = 0.f;

	// Shares of the push: away from the centre, along Direction (a unit vector or zero), and round the
	// centre counter-clockwise seen from above (negative for clockwise).
	float Outward = 1.f;
	FVector2D Direction = FVector2D::ZeroVector;
	float Swirl = 0.f;

	// Seconds since it began and how long it lasts. A lifetime of 0 never fades: the owner replaces or
	// clears it (the farmer's steps).
	float Age = 0.f;
	float Lifetime = 0.f;
};


// What the wind is trying to do: the day's direction and the weather's speed times the day's strength.
// Lulls (WindRules::GetLull) are applied on top while advancing.
struct FWindTarget
{
	// World yaw the wind blows towards, in degrees.
	float Yaw = 30.f;

	// In the weather's units (FWeatherLook::WindSpeed).
	float Speed = 1.f;
};


// The wind at one moment. Everything that moves is integrated here frame by frame, not computed
// from the clock, so a change of speed or direction never makes the clouds or gusts jump.
struct FWindState
{
	// Eased towards the target; Yaw already includes the wander.
	float Yaw = 30.f;
	float Speed = 1.f;

	// The steady lean now (LeanFor the speed).
	float Lean = 0.f;

	// How far the clouds have drifted, in wind-speed seconds (the sky materials scale it to their size).
	FVector2D CloudOffset = FVector2D::ZeroVector;

	// How far the gust pattern has travelled, in cm, wrapped to GetGustPeriod.
	FVector2D GustOffset = FVector2D::ZeroVector;

	// Radians, wrapped to one turn.
	float SwayPhase = 0.f;
	float FlutterPhase = 0.f;

	// Seconds advanced so far, for the wander.
	double Seconds = 0.0;

	// The farmer's steps (Lean 0 when standing still), then short-lived puffs, oldest first.
	FWindPuff StepPuff;
	TArray<FWindPuff> Puffs;

	bool bStarted = false;

	FVector2D GetDirection() const;
};


// The wind's rules, apart from any world, so the CPU and the materials (M_ToonProp's sway, the sky's
// clouds) follow one definition. WindSetupCommandlet repeats the gust, puff and crown rules in HLSL.
namespace WindRules
{
	// MPC_World has room for this many puffs at once; the step puff takes one of them.
	inline constexpr int32 MaxPuffs = 4;

	// The gust noise repeats every this many gust sizes, so its offset can wrap without a seam.
	inline constexpr int32 GustPeriodCells = 64;

	CHILLFARMGAME_API float LeanFor(float InSpeed, const FWindTuning& InTuning);

	// Share of crown motion to use, from the instance's height along its scaled local up axis in cm.
	CHILLFARMGAME_API float GetTreeBlend(float InHeightWorld);

	// Crown and branch weight from the vertex and bounds in instance space, with the pivot at the trunk foot.
	CHILLFARMGAME_API float GetCrownWeight(const FVector3f& InLocalPos, const FVector3f& InBoundsMin,
		const FVector3f& InBoundsMax);

	// Crown's horizontal offset in cm before the tree blend. InGust is the sampled gust (0..1),
	// InPoint is the vertex in world space, and InWeight is the crown mask at that vertex.
	CHILLFARMGAME_API FVector2f GetCrownOffset(const FWindState& InState, const FWindTuning& InTuning,
		const FVector3f& InPoint, float InGust, float InHeightWorld, float InResponse, float InWeight);

	CHILLFARMGAME_API double GetGustPeriod(const FWindTuning& InTuning);

	// The wind the weather asks for now: the day's direction, the weather's wind speed times the day's
	// strength (FDayWeather::WindStrength).
	CHILLFARMGAME_API FWindTarget MakeTarget(float InDayYaw, float InDayStrength, const FWeatherLook& InLook);

	// The share of the day's wind blowing at a moment, 1 - LullDepth .. 1.
	CHILLFARMGAME_API float GetLull(double InSeconds, const FWindTuning& InTuning);

	// Eases towards the target and moves the gusts, clouds, phases and puffs on by InDeltaSeconds. The
	// first call starts at the target.
	CHILLFARMGAME_API void Advance(FWindState& InOutState, const FWindTarget& InTarget, const FWindTuning& InTuning, float InDeltaSeconds);

	// The wander around the day's direction, in degrees, at a moment.
	CHILLFARMGAME_API float GetWander(double InSeconds, const FWindTuning& InTuning);

	// Adds a puff; when all slots are taken the oldest short-lived one makes room.
	CHILLFARMGAME_API void AddPuff(FWindState& InOutState, const FWindPuff& InPuff);

	// The puffs as MPC_World gets them, at most MaxPuffs: the step puff when the farmer moves, then the
	// newest short-lived ones. Lean already faded by age.
	CHILLFARMGAME_API TArray<FWindPuff, TInlineAllocator<MaxPuffs>> GetActivePuffs(const FWindState& InState);

	// A short-lived puff where a tool was used.
	CHILLFARMGAME_API FWindPuff MakeToolPuff(const FVector2D& InCenter, const FWindTuning& InTuning);

	// The farmer's steps at a position and horizontal velocity (cm/s): none when standing still.
	CHILLFARMGAME_API FWindPuff MakeStepPuff(const FVector2D& InPosition, const FVector2D& InVelocity, const FWindTuning& InTuning);

	// A puff's strength now, 0..1: a quick rise and a slow fade over its lifetime, 1 for a lifetime of 0.
	CHILLFARMGAME_API float GetPuffFade(const FWindPuff& InPuff);

	// One puff's push at a point, as a lean vector.
	CHILLFARMGAME_API FVector2D SamplePuff(const FWindPuff& InPuff, const FVector2D& InPoint);

	// How gusty it is at a point, 0 (calm between gusts) to 1 (the heart of one).
	CHILLFARMGAME_API float GetGust(const FWindState& InState, const FWindTuning& InTuning, const FVector2D& InPoint);

	// The wind at a point as a lean vector (share of height, pointing where plants bend): the steady
	// lean, raised by gusts, plus every active puff. The materials add the rocking and flutter on top.
	CHILLFARMGAME_API FVector2D Sample(const FWindState& InState, const FWindTuning& InTuning, const FVector2D& InPoint);

	// The gust noise itself, in 0..1, at a point in gust cells; repeats every InPeriodCells.
	CHILLFARMGAME_API float ValueNoise(const FVector2D& InCell, float InPeriodCells);
	CHILLFARMGAME_API float Hash(const FVector2D& InLatticePoint);
}
