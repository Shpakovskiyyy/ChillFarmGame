#include "WindRules.h"

#include "SkyLookData.h"


namespace WindRulesPrivate
{
	// HLSL's frac: always towards minus infinity, also for negative values.
	float Frac(float InValue)
	{
		return InValue - FMath::FloorToFloat(InValue);
	}

	double Wrap(double InValue, double InPeriod)
	{
		return InValue - InPeriod * FMath::FloorToDouble(InValue / InPeriod);
	}

	float SmoothStep(float InEdge0, float InEdge1, float InValue)
	{
		const float T = FMath::Clamp((InValue - InEdge0) / (InEdge1 - InEdge0), 0.f, 1.f);
		return T * T * (3.f - 2.f * T);
	}

	// Below this walking speed (cm/s) the farmer counts as standing.
	constexpr float StepPuffMinSpeed = 20.f;

	// Share of the step puff that pushes along the walk rather than away from the feet.
	constexpr float StepPuffForward = 0.4f;

	// A tool's puff also turns a little, which reads as a rustle rather than a blast.
	constexpr float ToolPuffSwirl = 0.35f;

	// A puff reaches full strength in this share of its life, then fades out.
	constexpr float PuffRiseShare = 0.125f;

	// Two octaves of gust noise and where they are cut into calm and gust.
	constexpr float GustOctaveWeight = 0.65f;
	constexpr float GustSecondOctaveOffset = 17.f;
	constexpr float GustCalmBelow = 0.45f;
	constexpr float GustFullAbove = 0.8f;

	// The wander is two slow waves at an odd ratio, so it never visibly repeats.
	constexpr float WanderSecondRatio = 1.73f;
	constexpr float WanderSecondPhase = 1.3f;

	// The lulls use another pair, so they do not keep step with the wander.
	constexpr float LullSecondRatio = 2.31f;
	constexpr float LullSecondPhase = 0.7f;
}


FVector2D FWindState::GetDirection() const
{
	const float Radians = FMath::DegreesToRadians(Yaw);
	return FVector2D(FMath::Cos(Radians), FMath::Sin(Radians));
}


float WindRules::LeanFor(float InSpeed, const FWindTuning& InTuning)
{
	return InTuning.MaxLean * (1.f - FMath::Exp(-FMath::Max(InSpeed, 0.f) * InTuning.LeanPerSpeed));
}

double WindRules::GetGustPeriod(const FWindTuning& InTuning)
{
	return static_cast<double>(GustPeriodCells) * FMath::Max(InTuning.GustSize, 1.f);
}

FWindTarget WindRules::MakeTarget(float InDayYaw, float InDayStrength, const FWeatherLook& InLook)
{
	FWindTarget Target;
	Target.Yaw = InDayYaw;
	Target.Speed = InLook.WindSpeed * FMath::Max(InDayStrength, 0.f);
	return Target;
}

float WindRules::GetLull(double InSeconds, const FWindTuning& InTuning)
{
	using namespace WindRulesPrivate;
	const double Turns = InSeconds / FMath::Max(InTuning.LullSeconds, 1.f);
	const double Wave = 0.6 * FMath::Sin(UE_DOUBLE_TWO_PI * Turns) + 0.4 * FMath::Sin(UE_DOUBLE_TWO_PI * LullSecondRatio * Turns + LullSecondPhase);
	return 1.f - InTuning.LullDepth * static_cast<float>(0.5 + 0.5 * Wave);
}

float WindRules::GetWander(double InSeconds, const FWindTuning& InTuning)
{
	using namespace WindRulesPrivate;
	const double Turns = InSeconds / FMath::Max(InTuning.WanderSeconds, 1.f);
	const double Wave = 0.6 * FMath::Sin(UE_DOUBLE_TWO_PI * Turns) + 0.4 * FMath::Sin(UE_DOUBLE_TWO_PI * WanderSecondRatio * Turns + WanderSecondPhase);
	return InTuning.WanderDegrees * static_cast<float>(Wave);
}

void WindRules::Advance(FWindState& InOutState, const FWindTarget& InTarget, const FWindTuning& InTuning, float InDeltaSeconds)
{
	using namespace WindRulesPrivate;

	const float Delta = FMath::Max(InDeltaSeconds, 0.f);
	InOutState.Seconds += Delta;
	const float Wanted = InTarget.Yaw + GetWander(InOutState.Seconds, InTuning);
	const float WantedSpeed = FMath::Max(InTarget.Speed, 0.f) * GetLull(InOutState.Seconds, InTuning);

	if (!InOutState.bStarted)
	{
		InOutState.Yaw = FRotator::ClampAxis(Wanted);
		InOutState.Speed = WantedSpeed;
		InOutState.bStarted = true;
	}
	else
	{
		// Frame-rate independent easing; the shortest way round for the direction.
		const float Alpha = 1.f - FMath::Exp(-Delta / FMath::Max(InTuning.EaseSeconds, 0.1f));
		InOutState.Yaw = FRotator::ClampAxis(InOutState.Yaw + FMath::FindDeltaAngleDegrees(InOutState.Yaw, Wanted) * Alpha);
		InOutState.Speed = FMath::Lerp(InOutState.Speed, WantedSpeed, Alpha);
	}

	InOutState.Lean = LeanFor(InOutState.Speed, InTuning);

	const FVector2D Direction = InOutState.GetDirection();
	InOutState.CloudOffset += Direction * (InOutState.Speed * Delta);

	const double Period = GetGustPeriod(InTuning);
	const FVector2D Gust = InOutState.GustOffset + Direction * (InTuning.GustSpeedPerWind * InOutState.Speed * Delta);
	InOutState.GustOffset = FVector2D(Wrap(Gust.X, Period), Wrap(Gust.Y, Period));

	const float SwayHz = InTuning.SwayFrequency * (0.75f + 0.25f * InOutState.Speed);
	InOutState.SwayPhase = static_cast<float>(Wrap(InOutState.SwayPhase + UE_TWO_PI * SwayHz * Delta, UE_DOUBLE_TWO_PI));
	InOutState.FlutterPhase = static_cast<float>(Wrap(InOutState.FlutterPhase + UE_TWO_PI * InTuning.FlutterFrequency * Delta, UE_DOUBLE_TWO_PI));

	for (FWindPuff& Puff : InOutState.Puffs) Puff.Age += Delta;
	InOutState.Puffs.RemoveAll([](const FWindPuff& InPuff) { return InPuff.Lifetime > 0.f && InPuff.Age >= InPuff.Lifetime; });
}

void WindRules::AddPuff(FWindState& InOutState, const FWindPuff& InPuff)
{
	if (InPuff.Lean <= 0.f || InPuff.Radius <= 0.f) return;
	while (InOutState.Puffs.Num() >= MaxPuffs) InOutState.Puffs.RemoveAt(0);
	InOutState.Puffs.Add(InPuff);
}

float WindRules::GetPuffFade(const FWindPuff& InPuff)
{
	if (InPuff.Lifetime <= 0.f) return 1.f;
	const float T = FMath::Clamp(InPuff.Age / InPuff.Lifetime, 0.f, 1.f);
	const float Rise = FMath::Min(1.f, T / WindRulesPrivate::PuffRiseShare);
	return Rise * FMath::Square(1.f - T);
}

TArray<FWindPuff, TInlineAllocator<WindRules::MaxPuffs>> WindRules::GetActivePuffs(const FWindState& InState)
{
	TArray<FWindPuff, TInlineAllocator<MaxPuffs>> Active;
	const auto AddFaded = [&Active](const FWindPuff& InPuff)
	{
		FWindPuff Faded = InPuff;
		Faded.Lean *= GetPuffFade(InPuff);
		Faded.Age = 0.f;
		Faded.Lifetime = 0.f;
		if (Faded.Lean > 0.f) Active.Add(Faded);
	};

	if (InState.StepPuff.Lean > 0.f) AddFaded(InState.StepPuff);
	for (int32 Index = InState.Puffs.Num() - 1; Index >= 0 && Active.Num() < MaxPuffs; --Index)
	{
		AddFaded(InState.Puffs[Index]);
	}
	return Active;
}

FWindPuff WindRules::MakeToolPuff(const FVector2D& InCenter, const FWindTuning& InTuning)
{
	FWindPuff Puff;
	Puff.Center = InCenter;
	Puff.Radius = InTuning.ToolPuffRadius;
	Puff.Lean = InTuning.ToolPuffLean;
	Puff.Outward = 1.f;
	Puff.Swirl = WindRulesPrivate::ToolPuffSwirl;
	Puff.Lifetime = InTuning.ToolPuffSeconds;
	return Puff;
}

FWindPuff WindRules::MakeStepPuff(const FVector2D& InPosition, const FVector2D& InVelocity, const FWindTuning& InTuning)
{
	using namespace WindRulesPrivate;

	FWindPuff Puff;
	Puff.Center = InPosition;
	Puff.Radius = InTuning.StepPuffRadius;

	const double Speed = InVelocity.Size();
	if (Speed < StepPuffMinSpeed) return Puff;

	Puff.Lean = InTuning.StepPuffLean * FMath::Min(1.f, static_cast<float>(Speed) / InTuning.StepPuffFullSpeed);
	Puff.Outward = 1.f;
	Puff.Direction = InVelocity / Speed * StepPuffForward;
	return Puff;
}

FVector2D WindRules::SamplePuff(const FWindPuff& InPuff, const FVector2D& InPoint)
{
	// As in M_ToonProp: (1 - x^2)^2 falls smoothly to 0 at the rim, with no edge to see.
	const FVector2D Offset = InPoint - InPuff.Center;
	const double Distance = Offset.Size();
	const double X = FMath::Clamp(Distance / FMath::Max(InPuff.Radius, 1.f), 0.0, 1.0);
	const double Falloff = FMath::Square(1.0 - X * X);
	const FVector2D Away = Offset / FMath::Max(Distance, 1.0);
	const FVector2D Round(-Away.Y, Away.X);
	return (Away * InPuff.Outward + Round * InPuff.Swirl + InPuff.Direction) * (InPuff.Lean * GetPuffFade(InPuff) * Falloff);
}

float WindRules::Hash(const FVector2D& InLatticePoint)
{
	// Dave Hoskins' hash12, in floats only, so the shader gives the same numbers.
	using WindRulesPrivate::Frac;
	const float PX = static_cast<float>(InLatticePoint.X);
	const float PY = static_cast<float>(InLatticePoint.Y);
	float X = Frac(PX * 0.1031f);
	float Y = Frac(PY * 0.1031f);
	float Z = Frac(PX * 0.1031f);
	const float Dot = X * (Y + 33.33f) + Y * (Z + 33.33f) + Z * (X + 33.33f);
	X += Dot;
	Y += Dot;
	Z += Dot;
	return Frac((X + Y) * Z);
}

float WindRules::ValueNoise(const FVector2D& InCell, float InPeriodCells)
{
	const float CX = static_cast<float>(InCell.X);
	const float CY = static_cast<float>(InCell.Y);
	const float IX = FMath::FloorToFloat(CX);
	const float IY = FMath::FloorToFloat(CY);
	const float FX = CX - IX;
	const float FY = CY - IY;
	const float UX = FX * FX * (3.f - 2.f * FX);
	const float UY = FY * FY * (3.f - 2.f * FY);

	const auto Corner = [InPeriodCells](float InX, float InY)
	{
		const float WX = InX - InPeriodCells * FMath::FloorToFloat(InX / InPeriodCells);
		const float WY = InY - InPeriodCells * FMath::FloorToFloat(InY / InPeriodCells);
		return Hash(FVector2D(WX, WY));
	};
	const float A = Corner(IX, IY);
	const float B = Corner(IX + 1.f, IY);
	const float C = Corner(IX, IY + 1.f);
	const float D = Corner(IX + 1.f, IY + 1.f);
	return FMath::Lerp(FMath::Lerp(A, B, UX), FMath::Lerp(C, D, UX), UY);
}

float WindRules::GetGust(const FWindState& InState, const FWindTuning& InTuning, const FVector2D& InPoint)
{
	using namespace WindRulesPrivate;
	const FVector2D Cell = (InPoint - InState.GustOffset) / FMath::Max(InTuning.GustSize, 1.f);
	const float Period = static_cast<float>(GustPeriodCells);
	const float Noise = GustOctaveWeight * ValueNoise(Cell, Period)
		+ (1.f - GustOctaveWeight) * ValueNoise(Cell * 2.0 + FVector2D(GustSecondOctaveOffset), 2.f * Period);
	return SmoothStep(GustCalmBelow, GustFullAbove, Noise);
}

FVector2D WindRules::Sample(const FWindState& InState, const FWindTuning& InTuning, const FVector2D& InPoint)
{
	FVector2D Lean = InState.GetDirection() * (InState.Lean * (1.f + InTuning.GustLean * GetGust(InState, InTuning, InPoint)));
	for (const FWindPuff& Puff : GetActivePuffs(InState)) Lean += SamplePuff(Puff, InPoint);
	return Lean;
}
