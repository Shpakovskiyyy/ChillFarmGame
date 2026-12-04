#include "OcclusionRules.h"

namespace OcclusionRules
{
	float ComputeOpacity(const FVector3f& InPixel, const FVector3f& InCamera, float InStrength, const FTarget& InPawn, const FTarget& InCursor,
		const FShape& InShape, float InMinRise)
	{
		// Line for line ShaderCode.
		auto Hide = 0.f;
		for (const auto* Target : { &InPawn, &InCursor })
		{
			if (Target->TanHalfAngle <= 0.f) continue;
			const auto Axis = Target->Location - InCamera;
			const auto Len = Axis.Length();
			if (Len < 1.f) continue;
			const auto Dir = Axis / Len;
			const auto V = InPixel - InCamera;
			const auto Along = FVector3f::DotProduct(V, Dir);
			if (Along <= 0.f) continue;
			const auto Ratio = (V - Along * Dir).Length() / (Along * Target->TanHalfAngle);
			const auto Soft = FMath::Max(InShape.SoftEdge, 0.001f);
			const auto Edge = 1.f - FMath::Clamp((Ratio - (1.f - Soft)) / Soft, 0.f, 1.f);
			const auto Front = FMath::Clamp((Len - Along) / FMath::Max(InShape.DepthSoft, 1.f), 0.f, 1.f);
			Hide = FMath::Max(Hide, Edge * Front);
		}
		const auto Rise = FMath::Clamp((InPixel.Z - InShape.FeetZ - InMinRise) / 30.f, 0.f, 1.f);
		Hide *= Rise * FMath::Clamp(InStrength, 0.f, 1.f);
		return FMath::Lerp(1.f, InShape.MinOpacity, Hide);
	}

	float TanForScreenFraction(float InScreenFraction, float InHorizontalFovDegrees, float InAspect)
	{
		const auto TanHalfHorizontal = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(InHorizontalFovDegrees, 1.f, 170.f) * 0.5f));
		const auto TanHalfVertical = TanHalfHorizontal / FMath::Max(InAspect, 0.01f);
		return FMath::Max(InScreenFraction, 0.f) * TanHalfVertical;
	}
}
