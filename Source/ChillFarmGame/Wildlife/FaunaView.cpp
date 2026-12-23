#include "FaunaView.h"


namespace FaunaView
{
	bool IsInView(const FFaunaViewpoint& InView, const FVector& InPoint, float InRadius)
	{
		const auto Local = InView.Rotation.UnrotateVector(InPoint - InView.Location);
		const auto Reach = InRadius + FrameMargin;
		if (Local.X <= -Reach) return false;

		const auto Across = FMath::Tan(FMath::DegreesToRadians(InView.FieldOfView) * 0.5f);
		const auto Up = Across / FMath::Max(InView.AspectRatio, 0.1f);
		const auto Ahead = FMath::Max(Local.X, 0.0);
		return FMath::Abs(Local.Y) <= Ahead * Across + Reach && FMath::Abs(Local.Z) <= Ahead * Up + Reach;
	}

	bool CanAppear(const FFaunaViewpoint& InView, const FVector& InFarmer, const FVector& InPoint, float InRadius,
		float InKeepOff, bool bInFirstSight)
	{
		const auto Distance = FVector::Dist2D(InFarmer, InPoint);
		if (Distance > AppearDistance || Distance < InKeepOff) return false;
		return bInFirstSight || !IsInView(InView, InPoint, InRadius);
	}

	bool CanRemove(const FFaunaViewpoint& InView, const FVector& InFarmer, const FVector& InPoint, float InRadius, bool bInLeaving)
	{
		const auto Distance = FVector::Dist2D(InFarmer, InPoint);
		if (Distance > ForgetDistance) return true;
		if (Distance < (bInLeaving ? LeftDistance : RemoveDistance)) return false;
		return !IsInView(InView, InPoint, InRadius);
	}
}
