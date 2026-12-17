#include "OcclusionRules.h"

namespace OcclusionRules
{
	float ComputeOpacity(const FVector3f& InPixel, const FVector3f& InCamera, float InStrength, const FTarget& InPawn, const FTarget& InCursor,
		const FShape& InShape, float InMinRise)
	{
		constexpr float MinConeSoftEdge = 0.001f;
		constexpr float RiseFadeDistanceCm = 30.f;

		// Line for line ConeOpacityShaderCode.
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
			const auto Soft = FMath::Max(InShape.SoftEdge, MinConeSoftEdge);
			const auto Edge = 1.f - FMath::Clamp((Ratio - (1.f - Soft)) / Soft, 0.f, 1.f);
			const auto Front = FMath::Clamp((Len - Along) / FMath::Max(InShape.DepthSoft, 1.f), 0.f, 1.f);
			Hide = FMath::Max(Hide, Edge * Front);
		}
		const auto Rise = FMath::Clamp((InPixel.Z - InShape.FeetZ - InMinRise) / RiseFadeDistanceCm, 0.f, 1.f);
		Hide *= Rise * FMath::Clamp(InStrength, 0.f, 1.f);
		return FMath::Lerp(1.f, InShape.MinOpacity, Hide);
	}

	FPadFade ComputePadFade(const FVector3f& InCenter, float InRadius, const FVector3f& InCamera,
		const FVector3f& InForward, float InStrength, const FTarget& InPawn, const FTarget& InCursor,
		float InOverlapShare, float InTransition)
	{
		constexpr float MinPadTransitionWidth = 0.0001f;

		// Line for line PadShaderCode.
		if (InRadius <= 0.f || InStrength <= 0.f) return {};
		const auto V = InCenter - InCamera;
		const auto Depth = FVector3f::DotProduct(V, InForward);
		if (Depth <= 1.f) return {};
		const auto InvDepth = 1.f / Depth;
		const auto Projected = V * InvDepth;
		const auto PadRadius = InRadius * InvDepth;
		const auto Width = FMath::Max(InTransition, MinPadTransitionWidth);
		auto Hide = 0.f;
		auto PawnHide = 0.f;
		for (const auto bPawn : { true, false })
		{
			const auto& Target = bPawn ? InPawn : InCursor;
			const auto Opening = Target.TanHalfAngle;
			const auto Required = bPawn ? 2.f * PadRadius * FMath::Clamp(InOverlapShare, 0.f, 1.f) : 0.f;
			if (Opening <= 0.f || 2.f * Opening < Required) continue;
			const auto T = Target.Location - InCamera;
			const auto TargetDepth = FVector3f::DotProduct(T, InForward);
			if (TargetDepth <= Depth) continue;
			const auto Distance = (Projected - T / TargetDepth).Length();
			const auto Edge = Opening + PadRadius - Distance - Required;
			const auto Front = (TargetDepth - Depth) * InvDepth;
			const auto TargetHide = FMath::SmoothStep(0.f, Width, FMath::Min(Edge, Front));
			if (bPawn) PawnHide = TargetHide;
			Hide = FMath::Max(Hide, TargetHide);
		}
		return { 1.f - Hide * FMath::Clamp(InStrength, 0.f, 1.f), PawnHide };
	}

	bool KeepsLeaf(const FVector3f& InPixel, const FVector3f& InCamera, const FVector3f& InForward,
		const FTarget& InPawn, const FPadFade& InPad, float InAmount, float InLeafLength, uint32 InSeed)
	{
		constexpr float LeafBasisVerticalDotThreshold = 0.999f;

		// Line for line LeafShaderCode, with the pad guard from the tree mask.
		const auto Opening = InPawn.TanHalfAngle;
		if (InPad.Opacity < 0.f || InPad.Opacity >= 1.f || InPad.PawnHide <= 0.f
			|| InAmount <= 0.f || InLeafLength <= 0.f || Opening <= 0.f)
		{
			return false;
		}

		const auto V = InPixel - InCamera;
		const auto T = InPawn.Location - InCamera;
		const auto Depth = FVector3f::DotProduct(V, InForward);
		const auto TargetDepth = FVector3f::DotProduct(T, InForward);
		if (Depth <= 1.f || TargetDepth <= 1.f) return false;
		const auto Offset = V / Depth - T / TargetDepth;
		const auto HalfLength = FMath::Min(0.5f * InLeafLength, LeafHalfLengthCap * Opening);
		const auto Inner = LeafMinRadius * Opening - HalfLength;
		const auto Outer = LeafMaxRadius * Opening + HalfLength;
		const auto RadiusSquared = Offset.SquaredLength();
		if (RadiusSquared < Inner * Inner || RadiusSquared > Outer * Outer) return false;

		const auto Axis = FMath::Abs(InForward.Z) > LeafBasisVerticalDotThreshold
			? FVector3f(0.f, 1.f, 0.f) : FVector3f(0.f, 0.f, 1.f);
		const auto Right = FVector3f::CrossProduct(Axis, InForward).GetUnsafeNormal();
		const auto Up = FVector3f::CrossProduct(InForward, Right);
		const auto Point = FVector2f(FVector3f::DotProduct(Offset, Right), FVector3f::DotProduct(Offset, Up));
		constexpr float Slice = UE_TWO_PI / LeafSlotCount;
		const int32 First = FMath::FloorToInt(FMath::Atan2(Point.Y, Point.X) / Slice);
		for (int32 Index = First - 1; Index <= First + 2; ++Index)
		{
			const uint32 Slot = static_cast<uint32>((Index + LeafSlotCount) % LeafSlotCount);
			uint32 Hash = ((Slot + 1u) * 0x9E3779B9u) ^ InSeed;
			Hash ^= Hash >> 16;
			Hash *= 0x7FEB352Du;
			Hash ^= Hash >> 15;
			if ((Hash & 255u) >= InAmount * 256.f) continue;

			const auto Radius = Opening * FMath::Lerp(LeafMinRadius, LeafMaxRadius, ((Hash >> 8) & 31u) / 31.f);
			const auto Jitter = FMath::Lerp(-LeafSlotJitter, LeafSlotJitter, ((Hash >> 13) & 31u) / 31.f);
			const auto Angle = Slice * (Slot + Jitter);
			const auto Size = HalfLength * FMath::Lerp(LeafMinSizeScale, 1.f, ((Hash >> 18) & 31u) / 31.f);
			const auto Turn = Angle + UE_HALF_PI
				+ FMath::Lerp(-LeafTurnSpread, LeafTurnSpread, ((Hash >> 23) & 31u) / 31.f);
			const auto Aspect = FMath::Lerp(LeafMinAspect, LeafMaxAspect, (Hash >> 28) / 15.f);
			const auto Radial = FVector2f(FMath::Cos(Angle), FMath::Sin(Angle));
			const auto Along = FVector2f(FMath::Cos(Turn), FMath::Sin(Turn));
			const auto Delta = Point - Radius * Radial;
			const auto X = FVector2f::DotProduct(Delta, Along) / Size;
			const auto Y = FVector2f::DotProduct(Delta, FVector2f(-Along.Y, Along.X)) / Size;
			if (Aspect * FMath::Abs(Y) + X * X <= 1.f) return true;
		}
		return false;
	}

	float TanForScreenFraction(float InScreenFraction, float InHorizontalFovDegrees, float InAspect)
	{
		constexpr float MaxHorizontalFovDegrees = 170.f;
		constexpr float MinProjectionAspect = 0.01f;
		const auto TanHalfHorizontal = FMath::Tan(FMath::DegreesToRadians(
			FMath::Clamp(InHorizontalFovDegrees, 1.f, MaxHorizontalFovDegrees) * 0.5f));
		const auto TanHalfVertical = TanHalfHorizontal / FMath::Max(InAspect, MinProjectionAspect);
		return FMath::Max(InScreenFraction, 0.f) * TanHalfVertical;
	}
}
