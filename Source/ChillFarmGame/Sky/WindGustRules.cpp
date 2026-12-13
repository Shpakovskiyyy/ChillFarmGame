#include "WindGustRules.h"


namespace WindGustRulesPrivate
{
	// The smooth step S(x) = t * t * (3 - 2 * t) with t = clamp(x, 0, 1): flat at both ends, so a
	// wind at the start or the end of a range sits exactly on it.
	float Smooth01(float InValue)
	{
		const float T = FMath::Clamp(InValue, 0.f, 1.f);
		return T * T * (3.f - 2.f * T);
	}

	// One of the seven wind-following values: the calm end at k = 0, the storm end at k = 1.
	float Between(float InCalm, float InStorm, float InK)
	{
		return FMath::Lerp(InCalm, InStorm, InK);
	}
}


FWindGustTierWeights WindGustRules::GetTierWeights(float InWind, const FWindGustTuning& InTuning)
{
	using namespace WindGustRulesPrivate;

	if (InWind < InTuning.DeadWind)
	{
		return FWindGustTierWeights();
	}

	const float u = Smooth01((InWind - InTuning.WindyStart) / InTuning.WindyRange);
	const float v = Smooth01((InWind - InTuning.StormStart) / InTuning.StormRange);

	FWindGustTierWeights Weights;
	Weights.Breeze = (1.f - u) * (1.f - v);
	Weights.Windy = u * (1.f - v);
	Weights.Storm = v;
	return Weights;
}

FWindGustValues WindGustRules::GetWindValues(float InWind, const FWindGustTuning& InTuning)
{
	using namespace WindGustRulesPrivate;

	const float k = FMath::Clamp((InWind - InTuning.ValueWindLow) / (InTuning.ValueWindHigh - InTuning.ValueWindLow), 0.f, 1.f);

	FWindGustValues Values;
	Values.SpawnGap = Between(InTuning.SpawnGapCalm, InTuning.SpawnGapStorm, k);
	Values.Hold = Between(InTuning.HoldCalm, InTuning.HoldStorm, k);
	Values.ExitSeconds = Between(InTuning.ExitCalm, InTuning.ExitStorm, k);
	Values.StartDelay = Between(InTuning.DelayCalm, InTuning.DelayStorm, k);
	Values.WidthScale = Between(InTuning.WidthCalm, InTuning.WidthStorm, k);
	Values.OpacityScale = Between(InTuning.OpacityCalm, InTuning.OpacityStorm, k);
	Values.LengthScale = Between(InTuning.LengthCalm, InTuning.LengthStorm, k);
	return Values;
}

float WindGustRules::RollSpawnGap(const FWindGustValues& InValues, FRandomStream& InStream, const FWindGustTuning& InTuning)
{
	// A rhythm that lands on the same beat every time reads as a machine, so each gap wobbles.
	const float Jitter = FMath::Lerp(InTuning.SpawnGapJitterLow, InTuning.SpawnGapJitterHigh, InStream.GetFraction());
	return InValues.SpawnGap * Jitter;
}

void WindGustRules::RefillBag(FWindGustBag& InOutBag, const TArray<FWindGustShape>& InPool, FRandomStream& InStream, const FWindGustTuning& InTuning)
{
	InOutBag.Indices.Reset();
	for (const FWindGustShape& Shape : InPool)
	{
		if (!Shape.bRare || InStream.GetFraction() < InTuning.RareChance)
		{
			InOutBag.Indices.Add(Shape.Index);
		}
	}
}

int32 WindGustRules::PickShape(FWindGustBag& InOutBag, const TArray<FWindGustShape>& InPool, FRandomStream& InStream, const FWindGustTuning& InTuning)
{
	if (InPool.IsEmpty())
	{
		return INDEX_NONE;
	}

	auto CountPickable = [&InOutBag]()
	{
		int32 Count = 0;
		for (const int32 Index : InOutBag.Indices)
		{
			if (Index != InOutBag.LastPicked)
			{
				++Count;
			}
		}
		return Count;
	};

	if (CountPickable() == 0)
	{
		RefillBag(InOutBag, InPool, InStream, InTuning);
	}

	const int32 Pickable = CountPickable();
	if (Pickable == 0)
	{
		return INDEX_NONE;
	}

	int32 Chosen = INDEX_NONE;
	if (Pickable == 1)
	{
		// The bag holds nothing but the last pick: repeating it is the only way out.
		for (const int32 Index : InOutBag.Indices)
		{
			if (Index != InOutBag.LastPicked)
			{
				Chosen = Index;
				break;
			}
		}
		if (Chosen == INDEX_NONE)
		{
			Chosen = InOutBag.LastPicked;
		}
	}
	else
	{
		const int32 Offset = FMath::Clamp(FMath::FloorToInt(InStream.GetFraction() * Pickable), 0, Pickable - 1);
		int32 Seen = 0;
		for (const int32 Index : InOutBag.Indices)
		{
			if (Index == InOutBag.LastPicked)
			{
				continue;
			}
			if (Seen == Offset)
			{
				Chosen = Index;
				break;
			}
			++Seen;
		}
	}

	InOutBag.LastPicked = Chosen;
	InOutBag.Indices.RemoveSingle(Chosen);
	return Chosen;
}

FWindGustVariation WindGustRules::RollVariation(FRandomStream& InStream, const FWindGustTuning& InTuning)
{
	FWindGustVariation Variation;
	Variation.Size = FMath::Lerp(InTuning.SizeLow, InTuning.SizeHigh, InStream.GetFraction());
	Variation.Bend = FMath::Lerp(InTuning.BendLow, InTuning.BendHigh, InStream.GetFraction());
	Variation.Curl = FMath::Lerp(InTuning.CurlLow, InTuning.CurlHigh, InStream.GetFraction());
	Variation.Slope = FMath::Lerp(InTuning.SlopeLow, InTuning.SlopeHigh, InStream.GetFraction());
	Variation.bMirrored = InStream.GetFraction() < InTuning.MirrorChance;
	return Variation;
}

FWindGust WindGustRules::MakeGust(float InWind, const TArray<float>& InRibbonLengths, const FWindGustTuning& InTuning)
{
	const FWindGustValues Values = GetWindValues(InWind, InTuning);

	FWindGust Gust;
	Gust.StartDelay = Values.StartDelay;
	Gust.Hold = Values.Hold;
	Gust.ExitSeconds = Values.ExitSeconds;
	Gust.Ribbons.Reserve(InRibbonLengths.Num());
	for (const float Length : InRibbonLengths)
	{
		FWindGustRibbon Ribbon;
		Ribbon.Length = Length;
		Gust.Ribbons.Add(Ribbon);
	}
	return Gust;
}

void WindGustRules::AdvanceGust(FWindGust& InOutGust, float InWind, float InDeltaSeconds, const FWindGustTuning& InTuning)
{
	const float FrameStart = InOutGust.Age;
	const float FrameEnd = FrameStart + InDeltaSeconds;
	const float Speed = InTuning.GustSpeedPerWind * FMath::Max(InWind, InTuning.DeadWind);
	const bool bWasDone = InOutGust.AllDoneAge < TNumericLimits<float>::Max();

	// When this frame carries the gust past the point where every ribbon is drawn, each ribbon's own
	// completion time is solved rather than taken from the frame end, so a long frame stays exact.
	float DoneAge = -1.f;

	for (int32 i = 0; i < InOutGust.Ribbons.Num(); ++i)
	{
		FWindGustRibbon& Ribbon = InOutGust.Ribbons[i];
		const float RibbonStart = FMath::Max(FrameStart, static_cast<float>(i) * InOutGust.StartDelay);
		const float Moved = Speed * FMath::Max(0.f, FrameEnd - RibbonStart);
		const float Target = Ribbon.Length + InTuning.SoftTip;

		if (!bWasDone && Speed > 0.f && Ribbon.Head < Target && Ribbon.Head + Moved >= Target)
		{
			const float RibbonDone = RibbonStart + (Target - Ribbon.Head) / Speed;
			DoneAge = FMath::Max(DoneAge, RibbonDone);
		}
		Ribbon.Head += Moved;
	}

	// DoneAge is the latest completion time among the ribbons that crossed in this frame; a ribbon
	// that completed in an earlier frame finished sooner, so this is the age the whole gust is done at.
	if (!bWasDone && DoneAge >= 0.f)
	{
		bool bAllComplete = true;
		for (const FWindGustRibbon& Ribbon : InOutGust.Ribbons)
		{
			bAllComplete &= Ribbon.Head >= Ribbon.Length + InTuning.SoftTip;
		}
		if (bAllComplete)
		{
			InOutGust.AllDoneAge = DoneAge;
		}
	}
	InOutGust.Age = FrameEnd;
}

bool WindGustRules::IsRibbonComplete(const FWindGust& InGust, int32 InIndex, const FWindGustTuning& InTuning)
{
	if (!InGust.Ribbons.IsValidIndex(InIndex))
	{
		return true;
	}
	return InGust.Ribbons[InIndex].Head >= InGust.Ribbons[InIndex].Length + InTuning.SoftTip;
}

float WindGustRules::GetExitStart(const FWindGust& InGust)
{
	if (InGust.AllDoneAge >= TNumericLimits<float>::Max())
	{
		return TNumericLimits<float>::Max();
	}
	return InGust.AllDoneAge + InGust.Hold;
}

float WindGustRules::GetRibbonFade(const FWindGust& InGust, int32 InIndex, const FWindGustTuning& InTuning)
{
	if (!InGust.Ribbons.IsValidIndex(InIndex))
	{
		return 1.f;
	}

	const float ExitStart = GetExitStart(InGust);
	if (ExitStart >= TNumericLimits<float>::Max())
	{
		return 0.f;
	}

	// The ribbons of a gust let go in turn, each FadeStaggerShare * i * StartDelay after the first.
	const float FadeStart = ExitStart + InTuning.FadeStaggerShare * InIndex * InGust.StartDelay;
	if (InGust.ExitSeconds <= 0.f)
	{
		return InGust.Age >= FadeStart ? 1.f : 0.f;
	}
	return FMath::Clamp((InGust.Age - FadeStart) / InGust.ExitSeconds, 0.f, 1.f);
}

bool WindGustRules::IsGustFinished(const FWindGust& InGust, const FWindGustTuning& InTuning)
{
	for (int32 i = 0; i < InGust.Ribbons.Num(); ++i)
	{
		if (GetRibbonFade(InGust, i, InTuning) < 1.f)
		{
			return false;
		}
	}
	return true;
}

bool WindGustRules::CanSpawnGust(int32 InAliveRibbons, int32 InNewRibbons, const FWindGustTuning& InTuning)
{
	return InAliveRibbons + InNewRibbons <= InTuning.MaxLiveRibbons;
}

bool WindGustRules::IsSpotAllowed(const FVector& InPoint, const FVector& InCamera, const FVector& InFarmer, const FWindGustTuning& InTuning)
{
	// Seen from above the camera, a line never passes in front of the farmer.
	if (InPoint.Z >= InCamera.Z)
	{
		return true;
	}

	// Where the camera's ray through the point meets the flat plane the farmer stands on.
	const float t = (InFarmer.Z - InCamera.Z) / (InPoint.Z - InCamera.Z);
	const FVector Landing = InCamera + (InPoint - InCamera) * t;
	const FVector2D Delta(InFarmer.X - Landing.X, InFarmer.Y - Landing.Y);
	return Delta.Size() >= InTuning.CoverRadius;
}

bool WindGustRules::AreSpotsAllowed(const TArray<FVector>& InPoints, const FVector& InCamera, const FVector& InFarmer, const FWindGustTuning& InTuning)
{
	for (const FVector& Point : InPoints)
	{
		if (!IsSpotAllowed(Point, InCamera, InFarmer, InTuning))
		{
			return false;
		}
	}
	return true;
}
