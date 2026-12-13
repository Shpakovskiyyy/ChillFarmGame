#pragma once

#include "CoreMinimal.h"


// The wind line tiers: painted lines over the farm that draw themselves, faster and more often the
// harder the wind blows. The rules behind them are pure: which shape comes next, how fast a line
// draws, when it fades and whether a spot is allowed. UWindGustComponent draws them.
enum class EWindGustTier : uint8
{
	Breeze,
	Windy,
	Storm,
};


// Every tunable number of this system, in one place. A plain struct: nothing here is reflected or
// saved, and a spec can build one with `const FWindGustTuning Tuning;`.
struct FWindGustTuning
{
	// --- Which tier: below DeadWind nothing spawns; above it the three weights are
	// breeze (1 - u)(1 - v), windy u(1 - v), storm v, with u and v smooth steps of the wind.
	float DeadWind = 0.3f;
	float WindyStart = 0.65f;
	float WindyRange = 1.30f;
	float StormStart = 1.60f;
	float StormRange = 1.40f;

	// Chance a rare shape joins a bag refill, against every plain shape always joining.
	float RareChance = 0.25f;

	// --- The wind-following values. k = clamp((w - ValueWindLow) / (ValueWindHigh - ValueWindLow), 0, 1)
	// and each value is Lerp(calm end, storm end, k). GustSpeedPerWind is kept in step with
	// FWindTuning::GustSpeedPerWind (WindRules.h); this header stays independent of it.
	float ValueWindLow = 0.8f;
	float ValueWindHigh = 3.0f;
	float SpawnGapCalm = 1.59f;
	float SpawnGapStorm = 0.98f;
	float SpawnGapJitterLow = 0.88f;
	float SpawnGapJitterHigh = 1.12f;
	float HoldCalm = 0.25f;
	float HoldStorm = 0.16f;
	float ExitCalm = 0.59f;
	float ExitStorm = 0.38f;
	float DelayCalm = 0.14f;
	float DelayStorm = 0.09f;
	float WidthCalm = 0.90f;
	float WidthStorm = 1.12f;
	float OpacityCalm = 0.91f;
	float OpacityStorm = 1.08f;
	float LengthCalm = 0.94f;
	float LengthStorm = 1.04f;

	// --- Per-spawn variation: one roll per gust, shared by its ribbons.
	float SizeLow = 0.88f;
	float SizeHigh = 1.10f;
	float BendLow = 0.78f;
	float BendHigh = 1.13f;
	float CurlLow = 0.76f;
	float CurlHigh = 1.17f;
	float SlopeLow = 0.075f;
	float SlopeHigh = 0.135f;
	float MirrorChance = 0.5f;

	// --- One gust's life. The head of a ribbon travels GustSpeedPerWind * max(w, DeadWind) cm per
	// second of the frame, with the wind of that frame, and is complete past its length plus SoftTip.
	float GustSpeedPerWind = 300.f;
	float SoftTip = 35.f;

	// Ribbon i of a gust starts its fade FadeStaggerShare * i * StartDelay after ribbon 0.
	float FadeStaggerShare = 0.3f;

	// --- Where a gust may be drawn: at most this many ribbons alive, and no spot whose ray from the
	// camera lands within CoverRadius (flat) of the farmer.
	int32 MaxLiveRibbons = 7;
	float CoverRadius = 250.f;
};


// Which tier the wind asks for, as shares that add up to one (all zero below the dead wind).
struct FWindGustTierWeights
{
	float Breeze = 0.f;
	float Windy = 0.f;
	float Storm = 0.f;
};


// The seven values that follow the wind, fixed for one gust.
struct FWindGustValues
{
	float SpawnGap = 0.f;
	float Hold = 0.f;
	float ExitSeconds = 0.f;
	float StartDelay = 0.f;
	float WidthScale = 0.f;
	float OpacityScale = 0.f;
	float LengthScale = 0.f;
};


// One roll of the per-spawn variation, shared by the ribbons of one gust.
struct FWindGustVariation
{
	float Size = 1.f;
	float Bend = 1.f;
	float Curl = 1.f;
	float Slope = 0.f;
	bool bMirrored = false;
};


// A line shape is only an index and the rare flag to these rules; the caller passes the pool of one tier
// in (WindGustShapes).
struct FWindGustShape
{
	int32 Index = INDEX_NONE;
	bool bRare = false;
};


// One tier's bag of shapes still to be drawn. Picks come out of the bag; the bag is refilled from
// the pool when nothing may be picked from it.
struct FWindGustBag
{
	TArray<int32> Indices;

	// The shape picked last from this tier, so the next pick is never the same one.
	int32 LastPicked = INDEX_NONE;
};


// One line of a gust: how long it is and how far its head has drawn.
struct FWindGustRibbon
{
	float Length = 0.f;
	float Head = 0.f;
};


// A gust on screen: some ribbons drawing in turn, then holding, then fading.
struct FWindGust
{
	TArray<FWindGustRibbon> Ribbons;

	float Age = 0.f;

	// Fixed at spawn from the wind at spawn, so a gust that outlives a lull keeps its own rhythm:
	// ribbon i starts i * StartDelay seconds after the gust, the exit starts Hold seconds after the
	// last ribbon is drawn, and each ribbon fades over ExitSeconds.
	float StartDelay = 0.f;
	float Hold = 0.f;
	float ExitSeconds = 0.f;

	// Age when the last ribbon finished drawing; still Max until it does.
	float AllDoneAge = TNumericLimits<float>::Max();
};


// The wind gust line rules, apart from any world: no actors, no meshes, no materials. All randomness
// comes from the FRandomStream the caller passes in, so one seed gives the same picks.
namespace WindGustRules
{
	// The three tier weights at a wind speed, all zero below the dead wind.
	CHILLFARMGAME_API FWindGustTierWeights GetTierWeights(float InWind, const FWindGustTuning& InTuning);

	// The seven values that follow the wind, half way at the middle of the range.
	CHILLFARMGAME_API FWindGustValues GetWindValues(float InWind, const FWindGustTuning& InTuning);

	// A spawn gap: the base times a random share between the jitter bounds.
	CHILLFARMGAME_API float RollSpawnGap(const FWindGustValues& InValues, FRandomStream& InStream, const FWindGustTuning& InTuning);

	// Every plain shape of the pool goes into the bag, each rare one with chance RareChance.
	CHILLFARMGAME_API void RefillBag(FWindGustBag& InOutBag, const TArray<FWindGustShape>& InPool, FRandomStream& InStream, const FWindGustTuning& InTuning);

	// Takes a random shape out of the bag, never the one picked last from this tier; refills from the
	// pool when nothing may be picked. INDEX_NONE for an empty pool; a pool needs at least two plain shapes.
	CHILLFARMGAME_API int32 PickShape(FWindGustBag& InOutBag, const TArray<FWindGustShape>& InPool, FRandomStream& InStream, const FWindGustTuning& InTuning);

	// One roll of the per-spawn variation: size, bend, curl, downward slope and whether the gust is
	// mirrored across the wind.
	CHILLFARMGAME_API FWindGustVariation RollVariation(FRandomStream& InStream, const FWindGustTuning& InTuning);

	// A gust with one ribbon per length in InRibbonLengths; its delay, hold and exit are fixed from
	// the wind at spawn.
	CHILLFARMGAME_API FWindGust MakeGust(float InWind, const TArray<float>& InRibbonLengths, const FWindGustTuning& InTuning);

	// Ages a gust by InDeltaSeconds at the wind of this frame. Each ribbon's head moves only with the
	// part of the frame after its own start, so a long frame never loses time.
	CHILLFARMGAME_API void AdvanceGust(FWindGust& InOutGust, float InWind, float InDeltaSeconds, const FWindGustTuning& InTuning = FWindGustTuning());

	CHILLFARMGAME_API bool IsRibbonComplete(const FWindGust& InGust, int32 InIndex, const FWindGustTuning& InTuning = FWindGustTuning());

	// Every ribbon has faded out.
	CHILLFARMGAME_API bool IsGustFinished(const FWindGust& InGust, const FWindGustTuning& InTuning = FWindGustTuning());

	// How far ribbon InIndex has faded, 0..1.
	CHILLFARMGAME_API float GetRibbonFade(const FWindGust& InGust, int32 InIndex, const FWindGustTuning& InTuning = FWindGustTuning());

	// Age at which the exit begins: the last ribbon drawn plus the hold. Max until then.
	CHILLFARMGAME_API float GetExitStart(const FWindGust& InGust);

	// A new gust is allowed only while alive plus new stays at the cap.
	CHILLFARMGAME_API bool CanSpawnGust(int32 InAliveRibbons, int32 InNewRibbons, const FWindGustTuning& InTuning);

	// Whether the ray from the camera through a ribbon point lands away enough from the farmer that
	// the farmer does not hide behind it. A point at or above the camera never covers.
	CHILLFARMGAME_API bool IsSpotAllowed(const FVector& InPoint, const FVector& InCamera, const FVector& InFarmer, const FWindGustTuning& InTuning);

	// False as soon as one point of the gust is not allowed.
	CHILLFARMGAME_API bool AreSpotsAllowed(const TArray<FVector>& InPoints, const FVector& InCamera, const FVector& InFarmer, const FWindGustTuning& InTuning);
}
