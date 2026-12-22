#include "OcclusionRules.h"

namespace OcclusionRules
{
	bool IsCut(const FVector3f& InPixel, const FVector3f& InCamera, float InStrength, const FOpening& InPawn,
		const FOpening& InCursor, const FOpeningShape& InShape, float InMinRise, bool bInKeepBelowFeet)
	{
		constexpr float MinLength = 0.001f;

		// Line for line OpeningShaderCode.
		if (InStrength <= 0.f || InPixel.Z <= InShape.FeetZ + InMinRise) return false;
		const auto V = InPixel - InCamera;
		const auto PixelDistance = FMath::Max(V.Length(), MinLength);
		const auto Ray = V / PixelDistance;
		for (const auto* Target : { &InPawn, &InCursor })
		{
			if (Target->Radius <= 0.f) continue;
			const auto W = Target->Location - InCamera;
			const auto Along = FVector3f::DotProduct(W, Ray);
			if (Along <= 1.f) continue;
			const auto Lift = FMath::Clamp((Ray.Z * Along - W.Z) / FMath::Max(1.f - Ray.Z * Ray.Z, MinLength),
				-Target->HalfHeight, Target->HalfHeight);
			const auto Reach = Along + Lift * Ray.Z;
			if (PixelDistance >= Reach - Target->FrontMargin) continue;
			const auto TargetFeetZ = Target->Location.Z - Target->HalfHeight;
			if (bInKeepBelowFeet && InCamera.Z + Reach * Ray.Z < TargetFeetZ) continue;
			const auto Miss = (W + FVector3f(0.f, 0.f, Lift) - Reach * Ray).Length();
			if (Miss >= Target->Radius * (1.f + 2.f * InShape.Scallop)) continue;
			const auto Right = FVector3f(-W.Y, W.X, 0.f) / FMath::Max(FVector2f(W.X, W.Y).Length(), MinLength);
			const auto Up = FVector3f::CrossProduct(W.GetSafeNormal(), Right);
			const auto Angle = FMath::Atan2(FVector3f::DotProduct(Ray, Up), FVector3f::DotProduct(Ray, Right));
			const auto Lobe = FMath::Abs(FMath::Sin(0.5f * ScallopCount * Angle))
				+ ScallopSway * FMath::Sin(3.f * Angle + 1.f);
			if (Miss < Target->Radius * (1.f + InShape.Scallop * Lobe)) return true;
		}
		return false;
	}

	float TreeFrontMargin(const FVector3f& InTreeOrigin, const FVector3f& InCamera, const FVector3f& InTarget, float InMargin)
	{
		constexpr float CutThroughMargin = -100000.f;

		const auto Tree = InTreeOrigin - InTarget;
		const auto View = InCamera - InTarget;
		return Tree.X * View.X + Tree.Y * View.Y > 0.f ? CutThroughMargin : InMargin;
	}

	float ComputeTreeOpening(float InOpening, float InTreeHalfWidth)
	{
		return FMath::Min(InOpening, FMath::Max(MinTreeOpening, TreeOpeningShare * InTreeHalfWidth));
	}

	float ComputeLeafLength(float InLength, float InToTargetScale)
	{
		const auto Halvings = FMath::FloorToFloat(FMath::Log2(FMath::Max(InToTargetScale, 1.f)) + LeafHalveBias);
		return InLength * FMath::Pow(2.f, -FMath::Clamp(Halvings, 0.f, MaxLeafHalvings));
	}

	FLeafRim ComputeLeafRim(const FVector2f& InPoint, const FVector2f& InToTarget, float InToTargetScale,
		float InRadius, float InHalfHeight, const FLeafShape& InShape)
	{
		constexpr float LeafJitter = 0.6f;
		constexpr float MinLeafScale = 0.75f;
		constexpr float MaxLeafScale = 1.1f;
		constexpr float MinLeafSize = 0.2f;
		constexpr float HalfBladeTone = 0.4f;
		constexpr float ToneMiddle = 0.25f; // Below a half: the leaves are a little lighter than the crown.
		constexpr int32 SearchCells = 2;
		constexpr float MinDistance = 0.001f;

		// Line for line the leaf part of OpeningShaderCode.
		FLeafRim Rim;
		const auto Leaf = InShape.Style != ERimStyle::Plain && InShape.Strength > 0.f ? InShape.Length : 0.f;
		if (Leaf <= 0.f) return Rim;
		const auto Length = ComputeLeafLength(Leaf, InToTargetScale);
		const auto CellSize = LeafCellSize * Length;
		const auto bSprig = InShape.Style == ERimStyle::Needles;
		const int32 CellX = FMath::FloorToInt(InPoint.X / CellSize);
		const int32 CellY = FMath::FloorToInt(InPoint.Y / CellSize);
		auto Best = -1.f;
		for (int32 Y = CellY - SearchCells; Y <= CellY + SearchCells; ++Y)
		{
			for (int32 X = CellX - SearchCells; X <= CellX + SearchCells; ++X)
			{
				uint32 Hash = (static_cast<uint32>(X) * 0x9E3779B9u) ^ (static_cast<uint32>(Y) * 0x85EBCA6Bu);
				Hash ^= Hash >> 16;
				Hash *= 0x7FEB352Du;
				Hash ^= Hash >> 15;
				const auto RandomX = (Hash & 255u) / 255.f;
				const auto RandomY = ((Hash >> 8) & 255u) / 255.f;
				const auto RandomZ = ((Hash >> 16) & 255u) / 255.f;
				const auto RandomW = (Hash >> 24) / 255.f;
				auto Delta = InPoint - FVector2f(X + 0.5f + LeafJitter * (RandomX - 0.5f),
					Y + 0.5f + LeafJitter * (RandomY - 0.5f)) * CellSize;
				auto Inward = InToTarget + Delta * InToTargetScale;
				Inward.Y += FMath::Clamp(-Inward.Y, -InHalfHeight, InHalfHeight);
				const auto Distance = FMath::Max(Inward.Length(), MinDistance);
				Inward /= Distance;
				const auto Beyond = (Distance - InRadius) / Leaf - LeafLetGo - InShape.Spread * (RandomZ - 0.5f);
				const auto Size = FMath::SmoothStep(0.f, LeafGrow, Beyond)
					* (1.f - FMath::SmoothStep(LeafReach - LeafGrow, LeafReach, Beyond))
					* FMath::Clamp(InShape.Strength, 0.f, 1.f) * FMath::Lerp(MinLeafScale, MaxLeafScale, RandomW);
				if (Size < MinLeafSize || RandomW <= Best) continue;
				Delta += Inward * (FMath::Max(1.f - Size, 0.f) * 0.5f * Length);
				const auto Turn = (bSprig ? SprigTurn : LeafTurn) * (2.f * RandomX - 1.f);
				const auto Tip = FVector2f(Inward.X * FMath::Cos(Turn) - Inward.Y * FMath::Sin(Turn),
					Inward.X * FMath::Sin(Turn) + Inward.Y * FMath::Cos(Turn));
				const auto Scale = 1.f / (0.5f * Length * Size);
				const auto Along = FVector2f::DotProduct(Delta, Tip) * Scale;
				const auto Across = FVector2f::DotProduct(Delta, FVector2f(-Tip.Y, Tip.X)) * Scale;
				const auto FromStalk = 0.5f + 0.5f * Along;
				const auto SprigHalf = SprigWidth * (1.f - FromStalk) * (1.f - SprigNotch * FMath::Frac(SprigTiers * FromStalk));
				const auto bOutside = bSprig ? FromStalk <= 0.f || FMath::Abs(Across) >= SprigHalf
					: LeafAspect * FMath::Abs(Across) + Along * Along >= 1.f;
				if (bOutside) continue;
				Best = RandomW;
				Rim.bLeaf = true;
				Rim.Tone = 1.f + InShape.Tone * (RandomY - ToneMiddle + (Across > 0.f ? HalfBladeTone : -HalfBladeTone));
			}
		}
		return Rim;
	}
}
