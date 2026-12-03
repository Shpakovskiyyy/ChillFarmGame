#pragma once

#include "CoreMinimal.h"

// Seeing the farmer through trees, rocks and banks (D39). Each frame the controller writes where the
// camera, the farmer and the cursor are into MPC_World; M_ToonProp and M_Terrain fade (dither) the
// pixels that lie inside a cone from the camera to the farmer, or to the point under the cursor, and in
// front of it. A cone with its tip at the camera covers the same circle on screen at any zoom.
//
// ComputeOpacity is the C++ twin of ShaderCode, kept side by side so they change together; the specs
// test the C++ one (OcclusionSpec), the setup commandlets put the HLSL into the materials.
namespace OcclusionRules
{
	// The MPC_World vectors (WorldParameters::CollectionPath).
	// SeeThroughCamera: xyz the camera's position, w strength 0..1 (0: nothing fades).
	inline const FName CameraParameter(TEXT("SeeThroughCamera"));
	// SeeThroughPawn: xyz the farmer's middle, w tan of the cone's half angle (0: off).
	inline const FName PawnParameter(TEXT("SeeThroughPawn"));
	// SeeThroughCursor: xyz the ground under the cursor, w tan of its cone's half angle (0: off).
	inline const FName CursorParameter(TEXT("SeeThroughCursor"));
	// SeeThroughShape: x the soft share of the cone's edge (0..1), y how far in front of the target a
	// pixel fades in fully (cm), z the farmer's feet height, w the opacity left at the cone's middle.
	inline const FName ShapeParameter(TEXT("SeeThroughShape"));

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

	// How opaque the pixel at InPixel stays, 1 (untouched) down to the shape's MinOpacity. InMinRise:
	// pixels lower than this above the feet never fade (the ground the farmer stands on, grass at the feet).
	float ComputeOpacity(const FVector3f& InPixel, const FVector3f& InCamera, float InStrength, const FTarget& InPawn, const FTarget& InCursor,
		const FShape& InShape, float InMinRise);

	// The tan of a cone's half angle that covers InScreenFraction of the screen's half height around the
	// screen's middle, for a horizontal field of view in degrees and a width / height aspect.
	float TanForScreenFraction(float InScreenFraction, float InHorizontalFovDegrees, float InAspect);

	// The HLSL for the material's Custom node: ComputeOpacity, then dithered into 0 or 1 for the opacity
	// mask. Its inputs: P (world position, float3), Camera, Pawn, Cursor, Shape (the four collection
	// vectors). The setup prepends "const float MinRise = <cm>;" per material. Custom nodes cannot declare
	// functions, hence the loop over the two targets.
	inline const TCHAR* ShaderCode = TEXT(R"HLSL(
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
if (Opacity >= 0.999) return 1.0;
// Screen-door dither (interleaved gradient noise), moved every frame so temporal AA blends it into a
// see-through look. The output goes to the opacity mask: 1 kept, 0 cut.
float2 Pixel = Parameters.SvPosition.xy + float(View.StateFrameIndexMod8) * float2(47.0, 17.0) * 0.695;
float Noise = frac(52.9829189 * frac(dot(Pixel, float2(0.06711056, 0.00583715))));
return Opacity > Noise ? 1.0 : 0.0;
)HLSL");
}
