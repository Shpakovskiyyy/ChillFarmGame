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
		const auto T = FMath::Clamp((InValue - InEdge0) / (InEdge1 - InEdge0), 0.f, 1.f);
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

float WindRules::GetTreeBlend(float InHeightWorld)
{
	// Keep in step with SwayCode in WindSetupCommandlet.
	constexpr float TreeBlendStartCm = 180.f;
	constexpr float TreeBlendEndCm = 260.f;
	return WindRulesPrivate::SmoothStep(TreeBlendStartCm, TreeBlendEndCm, InHeightWorld);
}

float WindRules::GetCrownWeight(const FVector3f& InLocalPos, const FVector3f& InBoundsMin, const FVector3f& InBoundsMax)
{
	using namespace WindRulesPrivate;

	// Keep in step with SwayCode in WindSetupCommandlet.
	constexpr float AboveBaseStartHeightShare = 0.35f;
	constexpr float AboveBaseFullHeightShare = 0.65f;
	constexpr float OuterStartRadiusShare = 0.30f;
	constexpr float OuterFullRadiusShare = 0.75f;
	constexpr float UpperStartHeightShare = 0.75f;
	constexpr float UpperFullHeightShare = 0.97f;

	const auto Height = FMath::Max(InBoundsMax.Z - InBoundsMin.Z, 1.f);
	const auto HeightShare = FMath::Clamp((InLocalPos.Z - InBoundsMin.Z) / Height, 0.f, 1.f);
	const auto ExtentX = FMath::Max(FMath::Abs(InBoundsMin.X), FMath::Abs(InBoundsMax.X));
	const auto ExtentY = FMath::Max(FMath::Abs(InBoundsMin.Y), FMath::Abs(InBoundsMax.Y));
	const auto Radius = FMath::Max(FMath::Max(ExtentX, ExtentY), 1.f);
	const auto RadiusShare = FVector2f(InLocalPos.X, InLocalPos.Y).Size() / Radius;
	const auto AboveBase = SmoothStep(AboveBaseStartHeightShare, AboveBaseFullHeightShare, HeightShare);
	const auto Outer = SmoothStep(OuterStartRadiusShare, OuterFullRadiusShare, RadiusShare);
	const auto Upper = SmoothStep(UpperStartHeightShare, UpperFullHeightShare, HeightShare);
	return AboveBase * FMath::Lerp(Outer, 1.f, Upper);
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
	constexpr double LullPrimaryWeight = 0.6;
	constexpr double LullSecondaryWeight = 0.4;
	const auto Turns = InSeconds / FMath::Max(InTuning.LullSeconds, 1.f);
	const auto Wave = LullPrimaryWeight * FMath::Sin(UE_DOUBLE_TWO_PI * Turns)
		+ LullSecondaryWeight * FMath::Sin(UE_DOUBLE_TWO_PI * LullSecondRatio * Turns + LullSecondPhase);
	return 1.f - InTuning.LullDepth * static_cast<float>(0.5 + 0.5 * Wave);
}

float WindRules::GetWander(double InSeconds, const FWindTuning& InTuning)
{
	using namespace WindRulesPrivate;
	constexpr double WanderPrimaryWeight = 0.6;
	constexpr double WanderSecondaryWeight = 0.4;
	const auto Turns = InSeconds / FMath::Max(InTuning.WanderSeconds, 1.f);
	const auto Wave = WanderPrimaryWeight * FMath::Sin(UE_DOUBLE_TWO_PI * Turns)
		+ WanderSecondaryWeight * FMath::Sin(UE_DOUBLE_TWO_PI * WanderSecondRatio * Turns + WanderSecondPhase);
	return InTuning.WanderDegrees * static_cast<float>(Wave);
}

void WindRules::Advance(FWindState& InOutState, const FWindTarget& InTarget, const FWindTuning& InTuning, float InDeltaSeconds)
{
	using namespace WindRulesPrivate;

	const auto Delta = FMath::Max(InDeltaSeconds, 0.f);
	InOutState.Seconds += Delta;
	const auto Wanted = InTarget.Yaw + GetWander(InOutState.Seconds, InTuning);
	const auto WantedSpeed = FMath::Max(InTarget.Speed, 0.f) * GetLull(InOutState.Seconds, InTuning);

	if (!InOutState.bStarted)
	{
		InOutState.Yaw = FRotator::ClampAxis(Wanted);
		InOutState.Speed = WantedSpeed;
		InOutState.bStarted = true;
	}
	else
	{
		// Frame-rate independent easing; the shortest way round for the direction.
		constexpr float MinWindEaseSeconds = 0.1f;
		const auto Alpha = 1.f - FMath::Exp(-Delta / FMath::Max(InTuning.EaseSeconds, MinWindEaseSeconds));
		InOutState.Yaw = FRotator::ClampAxis(InOutState.Yaw + FMath::FindDeltaAngleDegrees(InOutState.Yaw, Wanted) * Alpha);
		InOutState.Speed = FMath::Lerp(InOutState.Speed, WantedSpeed, Alpha);
	}

	InOutState.Lean = LeanFor(InOutState.Speed, InTuning);

	const auto Direction = InOutState.GetDirection();
	InOutState.CloudOffset += Direction * (InOutState.Speed * Delta);

	const auto Period = GetGustPeriod(InTuning);
	const auto Gust = InOutState.GustOffset + Direction * (InTuning.GustSpeedPerWind * InOutState.Speed * Delta);
	InOutState.GustOffset = FVector2D(Wrap(Gust.X, Period), Wrap(Gust.Y, Period));

	constexpr float SwayFrequencyBaseScale = 0.75f;
	constexpr float SwayFrequencyScalePerSpeed = 0.25f;
	const auto SwayHz = InTuning.SwayFrequency
		* (SwayFrequencyBaseScale + SwayFrequencyScalePerSpeed * InOutState.Speed);
	InOutState.SwayPhase = static_cast<float>(Wrap(InOutState.SwayPhase + UE_TWO_PI * SwayHz * Delta, UE_DOUBLE_TWO_PI));
	InOutState.FlutterPhase = static_cast<float>(Wrap(InOutState.FlutterPhase + UE_TWO_PI * InTuning.FlutterFrequency * Delta, UE_DOUBLE_TWO_PI));

	for (auto& Puff : InOutState.Puffs) Puff.Age += Delta;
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
	const auto T = FMath::Clamp(InPuff.Age / InPuff.Lifetime, 0.f, 1.f);
	const auto Rise = FMath::Min(1.f, T / WindRulesPrivate::PuffRiseShare);
	return Rise * FMath::Square(1.f - T);
}

TArray<FWindPuff, TInlineAllocator<WindRules::MaxPuffs>> WindRules::GetActivePuffs(const FWindState& InState)
{
	TArray<FWindPuff, TInlineAllocator<MaxPuffs>> Active;
	const auto AddFaded = [&Active](const FWindPuff& InPuff)
	{
		auto Faded = InPuff;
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

	const auto Speed = InVelocity.Size();
	if (Speed < StepPuffMinSpeed) return Puff;

	Puff.Lean = InTuning.StepPuffLean * FMath::Min(1.f, static_cast<float>(Speed) / InTuning.StepPuffFullSpeed);
	Puff.Outward = 1.f;
	Puff.Direction = InVelocity / Speed * StepPuffForward;
	return Puff;
}

FVector2D WindRules::SamplePuff(const FWindPuff& InPuff, const FVector2D& InPoint)
{
	// As in M_ToonProp: (1 - x^2)^2 falls smoothly to 0 at the rim, with no edge to see.
	const auto Offset = InPoint - InPuff.Center;
	const auto Distance = Offset.Size();
	const auto X = FMath::Clamp(Distance / FMath::Max(InPuff.Radius, 1.f), 0.0, 1.0);
	const auto Falloff = FMath::Square(1.0 - X * X);
	const auto Away = Offset / FMath::Max(Distance, 1.0);
	const FVector2D Round(-Away.Y, Away.X);
	return (Away * InPuff.Outward + Round * InPuff.Swirl + InPuff.Direction) * (InPuff.Lean * GetPuffFade(InPuff) * Falloff);
}

float WindRules::Hash(const FVector2D& InLatticePoint)
{
	// Dave Hoskins' hash12, in floats only, so the shader gives the same numbers.
	using WindRulesPrivate::Frac;
	const auto PX = static_cast<float>(InLatticePoint.X);
	const auto PY = static_cast<float>(InLatticePoint.Y);
	auto X = Frac(PX * 0.1031f);
	auto Y = Frac(PY * 0.1031f);
	auto Z = Frac(PX * 0.1031f);
	const auto Dot = X * (Y + 33.33f) + Y * (Z + 33.33f) + Z * (X + 33.33f);
	X += Dot;
	Y += Dot;
	Z += Dot;
	return Frac((X + Y) * Z);
}

float WindRules::ValueNoise(const FVector2D& InCell, float InPeriodCells)
{
	const auto CX = static_cast<float>(InCell.X);
	const auto CY = static_cast<float>(InCell.Y);
	const auto IX = FMath::FloorToFloat(CX);
	const auto IY = FMath::FloorToFloat(CY);
	const auto FX = CX - IX;
	const auto FY = CY - IY;
	const auto UX = FX * FX * (3.f - 2.f * FX);
	const auto UY = FY * FY * (3.f - 2.f * FY);

	const auto Corner = [InPeriodCells](float InX, float InY)
	{
		const auto WX = InX - InPeriodCells * FMath::FloorToFloat(InX / InPeriodCells);
		const auto WY = InY - InPeriodCells * FMath::FloorToFloat(InY / InPeriodCells);
		return Hash(FVector2D(WX, WY));
	};
	const auto A = Corner(IX, IY);
	const auto B = Corner(IX + 1.f, IY);
	const auto C = Corner(IX, IY + 1.f);
	const auto D = Corner(IX + 1.f, IY + 1.f);
	return FMath::Lerp(FMath::Lerp(A, B, UX), FMath::Lerp(C, D, UX), UY);
}

float WindRules::GetGust(const FWindState& InState, const FWindTuning& InTuning, const FVector2D& InPoint)
{
	using namespace WindRulesPrivate;
	const auto Cell = (InPoint - InState.GustOffset) / FMath::Max(InTuning.GustSize, 1.f);
	const auto Period = static_cast<float>(GustPeriodCells);
	const auto Noise = GustOctaveWeight * ValueNoise(Cell, Period)
		+ (1.f - GustOctaveWeight) * ValueNoise(Cell * 2.0 + FVector2D(GustSecondOctaveOffset), 2.f * Period);
	return SmoothStep(GustCalmBelow, GustFullAbove, Noise);
}

FVector2D WindRules::Sample(const FWindState& InState, const FWindTuning& InTuning, const FVector2D& InPoint)
{
	auto Lean = InState.GetDirection() * (InState.Lean * (1.f + InTuning.GustLean * GetGust(InState, InTuning, InPoint)));
	for (const auto& Puff : GetActivePuffs(InState)) Lean += SamplePuff(Puff, InPoint);
	return Lean;
}

FVector2f WindRules::GetCrownOffset(const FWindState& InState, const FWindTuning& InTuning, const FVector3f& InPoint,
	float InGust, float InHeightWorld, float InResponse, float InWeight)
{
	// Keep in step with the crown path in WindSetupCommandlet's SwayCode.
	constexpr float CrownClumpOffsetCm = 25.f;
	constexpr float StormStartLean = 0.042f;
	constexpr float StormFullLean = 0.072f;
	constexpr float MaxCrownWobbleShare = 0.30f;
	constexpr float CrownFlutterScale = 3.f;
	constexpr float MaxCrownFlutterShare = 0.04f;
	constexpr float CrownFlutterClumpPhaseScale = 2.f;
	constexpr float CrownBendScale = 1.6f;
	constexpr float CrownStormBendBoost = 1.5f;
	constexpr float CrownOffsetCapCm = 35.f;
	constexpr float MinCrownOffsetForCapCm = 0.0001f;

	const auto R = FMath::Clamp(InResponse, 0.f, 1.f);
	if (R <= 0.f || InWeight <= 0.f) return FVector2f::ZeroVector;

	const FVector2f Dir(InState.GetDirection());
	const FVector2f Point(InPoint.X, InPoint.Y);
	const auto GustLean = InState.Lean * (1.f + InTuning.GustLean * InGust);
	auto CrownBend = Dir * GustLean;
	for (const auto& Puff : GetActivePuffs(InState)) CrownBend += FVector2f(SamplePuff(Puff, FVector2D(Point)));

	const auto Clump = FMath::Sin(FVector3f::DotProduct(InPoint, FVector3f(0.020f, 0.022f, 0.018f)));
	const auto WaveNumber = UE_TWO_PI / FMath::Max(InTuning.SwayWavelength, 1.f);
	const auto CrownWave = FMath::Sin(InState.SwayPhase
		- (FVector2f::DotProduct(Point, Dir) + CrownClumpOffsetCm * Clump) * WaveNumber);
	// Strong wind throws crowns harder: farther, with a deeper wobble. Nothing changes on a clear day.
	const auto Storm = WindRulesPrivate::SmoothStep(StormStartLean, StormFullLean, InState.Lean);
	const auto Wobble = FMath::Min(FMath::Clamp(InTuning.SwayShare, 0.f, 1.f), MaxCrownWobbleShare)
		* (1.f + Storm) * CrownWave;
	const auto Fine = FMath::Min(FMath::Max(InTuning.FlutterAmount, 0.f) * CrownFlutterScale, MaxCrownFlutterShare)
		* (1.f + Storm) * FMath::Sin(InState.FlutterPhase + CrownFlutterClumpPhaseScale * Clump);
	CrownBend += Dir * (GustLean * (Wobble + Fine));

	const auto CrownOffset = CrownBend * (CrownBendScale * (1.f + CrownStormBendBoost * Storm) * InHeightWorld * R);
	const auto Cap = CrownOffsetCapCm * (1.f + Storm);
	return CrownOffset * (InWeight * FMath::Min(1.f, Cap / FMath::Max(CrownOffset.Size(), MinCrownOffsetForCapCm)));
}
