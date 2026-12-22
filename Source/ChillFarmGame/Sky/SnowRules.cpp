#include "SnowRules.h"


float SnowRules::GetCover(EWeatherType InYesterday, EWeatherType InToday, float InHoursSinceDawn)
{
	constexpr auto BuildHours = 4.f;
	constexpr auto MeltHours = 12.f;

	if (InToday == EWeatherType::Snow && InYesterday == EWeatherType::Snow) return 1.f;
	if (InToday == EWeatherType::Snow) return FMath::Clamp(InHoursSinceDawn / BuildHours, 0.f, 1.f);
	if (InYesterday == EWeatherType::Snow) return FMath::Clamp(1.f - InHoursSinceDawn / MeltHours, 0.f, 1.f);
	return 0.f;
}

FIntPoint SnowRules::SnapTrailCenter(const FVector2D& InWorldPosition)
{
	return FIntPoint(FMath::RoundToInt32(InWorldPosition.X / TrailTexelSize),
		FMath::RoundToInt32(InWorldPosition.Y / TrailTexelSize));
}

FVector2D SnowRules::GetTrailCenter(const FIntPoint& InCenterTexel)
{
	return FVector2D(InCenterTexel) * TrailTexelSize;
}

FVector2D SnowRules::GetTrailUV(const FVector2D& InWorldPosition, const FIntPoint& InCenterTexel)
{
	return (InWorldPosition - GetTrailCenter(InCenterTexel)) / TrailWindowSize + FVector2D(0.5);
}

FIntPoint SnowRules::GetTrailReadOffset(const FIntPoint& InOldCenter, const FIntPoint& InNewCenter)
{
	return InNewCenter - InOldCenter;
}

float SnowRules::GetTrailFade(float InDeltaSeconds, bool bInSnowing)
{
	return bInSnowing ? FMath::Clamp(InDeltaSeconds / TrailFillSeconds, 0.f, 1.f) : 0.f;
}

bool SnowRules::CanStampTrail(float InCover, bool bInWasGrounded, bool bInIsGrounded, double InDistance)
{
	// A jump, pawn change or teleport must never paint a line between two unrelated samples.
	constexpr double MaxStepDistance = 250.0;
	return InCover > 0.f && bInWasGrounded && bInIsGrounded
		&& InDistance > UE_KINDA_SMALL_NUMBER && InDistance <= MaxStepDistance;
}

TOptional<SnowRules::FFootprint> SnowRules::AdvanceStride(FStride& InOutStride,
	const FVector2D& InFrom, const FVector2D& InTo)
{
	const auto Span = InTo - InFrom;
	const auto Length = Span.Size();
	if (Length <= UE_KINDA_SMALL_NUMBER) return {};

	InOutStride.Distance += Length;
	if (InOutStride.Distance < StrideLength) return {};

	InOutStride.Distance = FMath::Fmod(InOutStride.Distance, StrideLength);

	FFootprint Print;
	Print.Forward = Span / Length;
	const FVector2D Left(Print.Forward.Y, -Print.Forward.X);
	const auto Side = InOutStride.bLeft ? 1.0 : -1.0;
	Print.Center = InTo - Print.Forward * FMath::Min(InOutStride.Distance, Length) + Left * (FootSpread * Side);
	InOutStride.bLeft = !InOutStride.bLeft;
	return Print;
}
