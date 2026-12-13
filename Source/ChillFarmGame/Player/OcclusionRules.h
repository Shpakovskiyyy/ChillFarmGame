#pragma once

#include "CoreMinimal.h"

// M_Terrain and baked tree wood fade pixels in separate cones. M_ToonProp parts whole baked crown pads
// around the farmer and cursor and keeps a few leaf shapes per tree around the farmer's opening.
namespace OcclusionRules
{
	// The MPC_World vectors (WorldParameters::CollectionPath).
	// SeeThroughCamera: xyz the camera's position, w strength 0..1 (0: nothing fades).
	inline const FName CameraParameter(TEXT("SeeThroughCamera"));
	// SeeThroughPawn: xyz the farmer's middle, w tan of the cone's half angle (0: off).
	inline const FName PawnParameter(TEXT("SeeThroughPawn"));
	// SeeThroughCursor: xyz the ground under the cursor, w tan of its cone's half angle (0: off).
	inline const FName CursorParameter(TEXT("SeeThroughCursor"));
	// SeeThroughShape: x the shared soft edge (0..1), y the terrain depth ramp (cm), z the shared feet
	// height, w the opacity left at the terrain cone's middle.
	inline const FName ShapeParameter(TEXT("SeeThroughShape"));

	// SeeThroughPadView: xyz the camera's unit forward vector, w the pad overlap share for the farmer.
	inline const FName PadViewParameter(TEXT("SeeThroughPadView"));
	// SeeThroughPadShape: pawn radius, cursor radius and transition width, in projection-plane units.
	inline const FName PadShapeParameter(TEXT("SeeThroughPadShape"));
	// SeeThroughWoodShape: pawn and cursor cone angles (tan of half angle), minimum opacity and depth ramp (cm).
	inline const FName WoodShapeParameter(TEXT("SeeThroughWoodShape"));
	// SeeThroughLeafShape: fraction of leaf slots filled and leaf length in projection-plane units.
	inline const FName LeafShapeParameter(TEXT("SeeThroughLeafShape"));
	inline constexpr float TreeWoodMinRise = 5.f;
	inline constexpr int32 LeafSlotCount = 24;
	inline constexpr float LeafSlotJitter = 1.10f; // Maximum angle offset in slices.
	inline constexpr float LeafMinRadius = 0.85f; // Share of the opening radius.
	inline constexpr float LeafMaxRadius = 1.25f;
	inline constexpr float LeafHalfLengthCap = 0.1f; // Share of the opening radius.
	inline constexpr float LeafMinSizeScale = 0.55f; // Share of the capped leaf length.
	inline constexpr float LeafTurnSpread = 0.95f; // Maximum turn from the tangent, in radians.
	inline constexpr float LeafMinAspect = 1.5f; // Length / width.
	inline constexpr float LeafMaxAspect = 3.f;

	struct FTarget
	{
		FVector3f Location = FVector3f::ZeroVector;
		float TanHalfAngle = 0.f; // 0: this target does not fade anything
	};

	struct FShape
	{
		float SoftEdge = 0.35f;
		float DepthSoft = 150.f;
		float FeetZ = 0.f;
		float MinOpacity = 0.2f;
	};

	struct FPadFade
	{
		float Opacity = 1.f;
		float PawnHide = 0.f;
	};

	// How opaque the pixel at InPixel stays, 1 (untouched) down to the shape's MinOpacity. InMinRise:
	// pixels lower than this above the feet never fade (the ground the farmer stands on, grass at the feet).
	float ComputeOpacity(const FVector3f& InPixel, const FVector3f& InCamera, float InStrength, const FTarget& InPawn, const FTarget& InCursor,
		const FShape& InShape, float InMinRise);

	// The tan of a cone's half angle that covers InScreenFraction of the screen's half height around the
	// screen's middle, for a horizontal field of view in degrees and a width / height aspect.
	float TanForScreenFraction(float InScreenFraction, float InHorizontalFovDegrees, float InAspect);

	// InForward is unit length. The target angles and transition are in projection-plane units
	// (tangent of the angle), and the pad is approximated by a circular disc at its centre's depth.
	// The farmer requires an overlap share. The cursor parts intersecting pads.
	FPadFade ComputePadFade(const FVector3f& InCenter, float InRadius, const FVector3f& InCamera,
		const FVector3f& InForward, float InStrength, const FTarget& InPawn, const FTarget& InCursor,
		float InOverlapShare, float InTransition);

	// Whether a parted crown-pad pixel is kept as a leaf. InForward is unit length and
	// InLeafLength uses the farmer's projection-plane units. All pads of one tree share InSeed.
	bool KeepsLeaf(const FVector3f& InPixel, const FVector3f& InCamera, const FVector3f& InForward,
		const FTarget& InPawn, const FPadFade& InPad, float InAmount, float InLeafLength, uint32 InSeed);

	// Runs in the vertex shader on one pad's transformed centre (V, relative to Camera) and Radius.
	// Passes combined opacity, the farmer's hide share and the tree seed to the pixel shader.
	inline const TCHAR* PadShaderCode = TEXT(R"HLSL(
if (Radius <= 0.0 || Camera.w <= 0.0) return float3(1.0, 0.0, 0.0);
float Depth = dot(V, PadView.xyz);
if (Depth <= 1.0) return float3(1.0, 0.0, 0.0);
float InvDepth = rcp(Depth);
float3 Projected = V * InvDepth;
float PadRadius = Radius * InvDepth;
float Width = max(PadShape.z, 0.0001);
float Hide = 0.0;
float PawnHide = 0.0;
[unroll] for (int i = 0; i < 2; ++i)
{
	float Opening = i == 0 ? PadShape.x : PadShape.y;
	float Required = i == 0 ? 2.0 * PadRadius * saturate(PadView.w) : 0.0;
	if (Opening <= 0.0 || 2.0 * Opening < Required) continue;
	float3 T = (i == 0 ? Pawn.xyz : Cursor.xyz) - Camera.xyz;
	float TargetDepth = dot(T, PadView.xyz);
	if (TargetDepth <= Depth) continue;
	float Distance = length(Projected - T / TargetDepth);
	float Edge = Opening + PadRadius - Distance - Required;
	float Front = (TargetDepth - Depth) * InvDepth;
	float TargetHide = smoothstep(0.0, Width, min(Edge, Front));
	if (i == 0) PawnHide = TargetHide;
	Hide = max(Hide, TargetHide);
}
return float3(1.0 - Hide * saturate(Camera.w), PawnHide, float(Seed));
)HLSL");

	// Runs on a crown-pad pixel using P, the same world position input as the wood cone.
	// A kept leaf returns a solid mask before the pad's temporal dither.
	inline const TCHAR* LeafShaderCode = TEXT(R"HLSL(
[branch] if (PadOpacity.y > 0.0 && LeafShape.x > 0.0 && LeafShape.y > 0.0 && PadShape.x > 0.0)
{
	float3 Forward = PadView.xyz;
	float3 V = P - Camera.xyz;
	float3 T = Pawn.xyz - Camera.xyz;
	float Depth = dot(V, Forward);
	float TargetDepth = dot(T, Forward);
	if (Depth > 1.0 && TargetDepth > 1.0)
	{
		float3 Offset = V / Depth - T / TargetDepth;
		float Opening = PadShape.x;
		float HalfLength = min(0.5 * LeafShape.y, LeafHalfLengthCap * Opening);
		float Inner = LeafMinRadius * Opening - HalfLength;
		float Outer = LeafMaxRadius * Opening + HalfLength;
		float RadiusSquared = dot(Offset, Offset);
		[branch] if (RadiusSquared >= Inner * Inner && RadiusSquared <= Outer * Outer)
		{
			float3 Axis = abs(Forward.z) > 0.999 ? float3(0, 1, 0) : float3(0, 0, 1);
			float3 Right = normalize(cross(Axis, Forward));
			float3 Up = cross(Forward, Right);
			float2 Point = float2(dot(Offset, Right), dot(Offset, Up));
			const float Slice = 6.28318530718 / float(LeafSlotCount);
			int First = (int)floor(atan2(Point.y, Point.x) / Slice);
			uint Seed = (uint)round(PadOpacity.z);
			// Jitter plus leaf reach is less than two slices. The nearest excluded slot is at least two away.
			[loop] for (int i = -1; i <= 2; ++i)
			{
				int Index = First + i;
				uint Slot = (uint)((Index + LeafSlotCount) % LeafSlotCount);
				uint Hash = ((Slot + 1u) * 0x9E3779B9u) ^ Seed;
				Hash ^= Hash >> 16;
				Hash *= 0x7FEB352Du;
				Hash ^= Hash >> 15;
				if ((Hash & 255u) >= LeafShape.x * 256.0) continue;

				float Radius = Opening * lerp(LeafMinRadius, LeafMaxRadius, ((Hash >> 8) & 31u) / 31.0);
				float Jitter = lerp(-LeafSlotJitter, LeafSlotJitter, ((Hash >> 13) & 31u) / 31.0);
				float Angle = Slice * (Slot + Jitter);
				float Size = HalfLength * lerp(LeafMinSizeScale, 1.0, ((Hash >> 18) & 31u) / 31.0);
				float Turn = Angle + 1.57079632679 + lerp(-LeafTurnSpread, LeafTurnSpread, ((Hash >> 23) & 31u) / 31.0);
				float Aspect = lerp(LeafMinAspect, LeafMaxAspect, (Hash >> 28) / 15.0);
				float2 Radial;
				sincos(Angle, Radial.y, Radial.x);
				float2 Along;
				sincos(Turn, Along.y, Along.x);
				float2 Delta = Point - Radius * Radial;
				float X = dot(Delta, Along) / Size;
				float Y = dot(Delta, float2(-Along.y, Along.x)) / Size;
				if (Aspect * abs(Y) + X * X <= 1.0) return 1.0;
			}
		}
	}
}
)HLSL");

	// Computes D39 cone opacity from P (world position), Camera, Pawn, Cursor, Shape and the
	// material's MinRise in cm. Terrain and tree wood share this code and the dither below.
	inline const TCHAR* ConeOpacityShaderCode = TEXT(R"HLSL(
float Hide = 0.0;
for (int i = 0; i < 2; ++i)
{
	float4 T = i == 0 ? Pawn : Cursor;
	if (T.w <= 0.0) continue;
	float3 Axis = T.xyz - Camera.xyz;
	float Len = length(Axis);
	if (Len < 1.0) continue;
	float3 Dir = Axis / Len;
	float3 V = P - Camera.xyz;
	float Along = dot(V, Dir);
	if (Along <= 0.0) continue;
	// 0 on the axis, 1 on the cone's edge.
	float Ratio = length(V - Along * Dir) / (Along * T.w);
	float Soft = max(Shape.x, 0.001);
	float Edge = 1.0 - saturate((Ratio - (1.0 - Soft)) / Soft);
	// Only what is in front of the target, fully from DepthSoft in front of it.
	float Front = saturate((Len - Along) / max(Shape.y, 1.0));
	Hide = max(Hide, Edge * Front);
}
float Rise = saturate((P.z - Shape.z - MinRise) / 30.0);
Hide *= Rise * saturate(Camera.w);
float Opacity = lerp(1.0, Shape.w, Hide);
)HLSL");

	inline const TCHAR* DitherShaderCode = TEXT(R"HLSL(
// Screen-door dither (interleaved gradient noise), moved every frame so temporal AA blends it into a
// see-through look. The output goes to the opacity mask: 1 kept, 0 cut.
float2 Pixel = Parameters.SvPosition.xy + float(View.StateFrameIndexMod8) * float2(47.0, 17.0) * 0.695;
float Noise = frac(52.9829189 * frac(dot(Pixel, float2(0.06711056, 0.00583715))));
return Opacity > Noise ? 1.0 : 0.0;
)HLSL");
}
