#pragma once

#include "CoreMinimal.h"

// One clean, scalloped opening around the farmer (and a smaller one at the cursor) cuts tree crowns, tree
// wood and terrain alike, with a hard edge and no haze. Crowns get a rim of leaves that stay where they are on the
// tree and grow and shrink as the opening passes.
namespace OcclusionRules
{
	// The MPC_World vectors (WorldParameters::CollectionPath).
	// SeeThroughCamera: xyz the camera's position, w strength 0..1 (0: nothing fades).
	inline const FName CameraParameter(TEXT("SeeThroughCamera"));
	// SeeThroughPawn: xyz the farmer's middle, w the terrain opening's radius (cm, 0: off).
	inline const FName PawnParameter(TEXT("SeeThroughPawn"));
	// SeeThroughCursor: xyz the ground under the cursor, w the terrain opening's radius there (cm, 0: off).
	inline const FName CursorParameter(TEXT("SeeThroughCursor"));
	// SeeThroughShape: x the scallops' depth as a share of the radius, y how far in front of the target the
	// cut stops (cm), z the feet height.
	inline const FName ShapeParameter(TEXT("SeeThroughShape"));

	// SeeThroughPadView: xyz the camera's unit forward vector.
	inline const FName PadViewParameter(TEXT("SeeThroughPadView"));
	// SeeThroughWoodShape: the tree opening's radius at the farmer and at the cursor (cm, 0: off).
	inline const FName TreeOpeningParameter(TEXT("SeeThroughWoodShape"));
	// SeeThroughLeafShape: x a rim leaf's length (cm), y how unevenly the leaves let go (share of the length),
	// z how much their tones differ, w strength 0..1 (0: no leaves).
	inline const FName LeafShapeParameter(TEXT("SeeThroughLeafShape"));
	// The scalar parameter of M_ToonProp that picks what a tree's rim is made of (ERimStyle).
	inline const FName RimStyleParameter(TEXT("RimStyle"));
	inline constexpr float TreeMinRise = -10000.f; // Down to the roots.

	// A scalloped outline: rounded lobes, uneven enough not to read as a cog.
	inline constexpr int32 ScallopCount = 11;
	inline constexpr float ScallopSway = 0.35f; // Share of the scallop depth.

	// The numbers are saved in the material instances (tools/tree_styles.json gives them out): only append.
	enum class ERimStyle : uint8
	{
		Plain = 0, // The clean scalloped edge.
		Broadleaf = 1,
		Needles = 2 // Fir sprigs.
	};

	// The rim's leaves, as shares of a leaf's length.
	inline constexpr float LeafCellSize = 0.48f;
	inline constexpr float LeafLetGo = -0.35f; // Where a leaf lets go, from the opening's radius outwards.
	inline constexpr float LeafReach = 0.7f; // How far out from there the leaf is still drawn.
	inline constexpr float LeafGrow = 0.25f; // The distance over which a leaf grows or shrinks.
	inline constexpr float LeafTurn = 0.6f; // Largest turn away from pointing inwards (radians).
	inline constexpr float LeafAspect = 1.6f;
	// A sprig narrows from its stalk to its tip in a few notched tiers, like a small fir.
	inline constexpr float SprigTurn = 0.4f;
	inline constexpr float SprigWidth = 0.62f; // Half its width at the stalk, as a share of half its length.
	inline constexpr float SprigTiers = 3.f;
	inline constexpr float SprigNotch = 0.5f; // How far a tier narrows before the next one starts.
	// The leaves lie on one plane per tree, this far above its root (cm), facing the camera. Every layer of the
	// crown shows the same leaves there, so a leaf stays whole where one clump ends and a deeper one goes on.
	inline constexpr float LeafPlaneHeight = 300.f;
	// A tree much nearer to the lens than the farmer would show giant leaves. They halve in size at set nearnesses,
	// not gradually, which would make them swim while the camera moves.
	inline constexpr float LeafHalveBias = 0.3f; // The first halving comes at a target 1.6 times as far as the tree.
	inline constexpr float MaxLeafHalvings = 4.f;
	inline constexpr float MinLeafPlaneDepth = 30.f; // cm. No leaves on a tree beside or behind the lens.

	// A tree narrower than the full opening gets a smaller one, or only crumbs of it would be left hanging.
	inline constexpr float TreeOpeningShare = 0.6f; // The opening's radius, as a share of the tree's half width.
	inline constexpr float MinTreeOpening = 65.f; // cm. Still shows the farmer.
	inline constexpr float MinLeafLengthScale = 0.65f; // Leaves shrink with the opening, down to this.

	// What the pad vertices pass on, added together.
	inline constexpr int32 TreeFlag = 1; // The opening may cut it.
	inline constexpr int32 FrontOfPawnFlag = 2;
	inline constexpr int32 FrontOfCursorFlag = 4;
	inline constexpr int32 CrownFlag = 8;
	inline constexpr int32 TreeWidthFlag = 16; // Times the tree's half width in steps of TreeWidthStep.
	inline constexpr float TreeWidthStep = 10.f; // cm
	inline constexpr int32 MaxTreeWidthSteps = 63;

	struct FOpening
	{
		FVector3f Location = FVector3f::ZeroVector;
		float Radius = 0.f; // cm. 0: this target does not cut anything
		float HalfHeight = 0.f; // cm. The opening wraps an upright line this long each way
		float FrontMargin = 40.f; // cm. The cut stops this far in front of the target
	};

	struct FOpeningShape
	{
		float Scallop = 0.12f;
		float FeetZ = 0.f;
	};

	// Whether the pixel at InPixel is cut away because it covers the farmer or the cursor's ground point.
	// InMinRise: pixels lower than this above the feet are never cut (the ground the farmer stands on).
	// bInKeepBelowFeet, for terrain: a view ray that passes under the target's feet would come out below the
	// ground and show the sky, so a bank is only cut above them.
	bool IsCut(const FVector3f& InPixel, const FVector3f& InCamera, float InStrength, const FOpening& InPawn,
		const FOpening& InCursor, const FOpeningShape& InShape, float InMinRise, bool bInKeepBelowFeet);

	// The margin for one tree's pixels. A tree rooted on the camera's side of the target is cut right through:
	// stopping at the target's depth would slice a trunk beside it and leave a loose ring.
	float TreeFrontMargin(const FVector3f& InTreeOrigin, const FVector3f& InCamera, const FVector3f& InTarget, float InMargin);

	// The opening's radius in one tree. InTreeHalfWidth: the tree's half width in the world (cm).
	float ComputeTreeOpening(float InOpening, float InTreeHalfWidth);

	struct FLeafShape
	{
		float Length = 46.f;
		float Spread = 0.35f;
		float Tone = 0.5f;
		float Strength = 1.f;
		ERimStyle Style = ERimStyle::Broadleaf;
	};

	// A leaf's length on the leaf plane, for a target InToTargetScale times as deep as the plane.
	float ComputeLeafLength(float InLength, float InToTargetScale);

	struct FLeafRim
	{
		bool bLeaf = false;
		float Tone = 1.f; // Multiplies the crown's colour.
	};

	// The rim leaf over a crown pixel, if any. InPoint: the pixel on the tree's leaf plane, along the screen's right and
	// up (cm). InToTarget: from the pixel to the target's middle in the same axes, at the target's depth.
	// InToTargetScale: target depth / leaf plane depth. InHalfHeight: the target's upright line as seen on screen.
	FLeafRim ComputeLeafRim(const FVector2f& InPoint, const FVector2f& InToTarget, float InToTargetScale,
		float InRadius, float InHalfHeight, const FLeafShape& InShape);

	// Sets Cut from P (world position), Camera, Pawn, Cursor (w: radius in cm), Shape, Margin (x farmer, y cursor), MinRise, KeepBelowFeet,
	// ScallopCount and ScallopSway, and for crowns (Crown) RimStyle, LeafShape, View (the camera's forward), PlaneDepth, PlaneMiddle and the
	// leaf constants. Sets LeafTone. The edge is hard on purpose: temporal AA smooths it, and nothing is left half faded.
	inline const TCHAR* OpeningShaderCode = TEXT(R"HLSL(
bool Cut = false;
float LeafTone = 1.0;
if (Camera.w > 0.0 && P.z > Shape.z + MinRise)
{
	float3 V = P - Camera.xyz;
	float PixelDistance = max(length(V), 0.001);
	float3 Ray = V / PixelDistance;
	for (int i = 0; i < 2; ++i)
	{
		float4 T = i == 0 ? Pawn : Cursor;
		if (T.w <= 0.0) continue;
		float3 W = T.xyz - Camera.xyz;
		float Along = dot(W, Ray);
		if (Along <= 1.0) continue;
		// The point of the target's upright line that is nearest to the view ray.
		float HalfHeight = i == 0 ? max(T.z - Shape.z, 0.0) : 0.0;
		float Lift = clamp((Ray.z * Along - W.z) / max(1.0 - Ray.z * Ray.z, 0.001), -HalfHeight, HalfHeight);
		float Reach = Along + Lift * Ray.z;
		if (PixelDistance >= Reach - (i == 0 ? Margin.x : Margin.y)) continue;
		if (KeepBelowFeet && Camera.z + Reach * Ray.z < T.z - HalfHeight) continue;
		float Miss = length(W + float3(0.0, 0.0, Lift) - Reach * Ray);
		float Leaf = Crown && RimStyle > 0.5 && LeafShape.w > 0.0 ? max(LeafShape.x, 0.0) : 0.0;
		if (Miss >= T.w * (1.0 + 2.0 * Shape.x) + 2.0 * Leaf) continue;
		// The angle around the target on screen shapes the outline.
		float3 Right = float3(-W.y, W.x, 0.0) / max(length(W.xy), 0.001);
		float3 Up = cross(normalize(W), Right);
		float Angle = atan2(dot(Ray, Up), dot(Ray, Right));
		float Lobe = abs(sin(0.5 * ScallopCount * Angle)) + ScallopSway * sin(3.0 * Angle + 1.0);
		bool Open = Miss < T.w * (1.0 + Shape.x * Lobe);
		[branch] if (Leaf > 0.0 && PlaneDepth > MinLeafPlaneDepth && Miss > T.w - 2.0 * Leaf)
		{
			float3 ScreenRight = float3(-View.y, View.x, 0.0) / max(length(View.xy), 0.001);
			float3 ScreenUp = cross(View, ScreenRight);
			float3 OnPlane = V * (PlaneDepth / max(dot(V, View), 1.0));
			float2 Point = float2(dot(OnPlane, ScreenRight), dot(OnPlane, ScreenUp)) - PlaneMiddle;
			float ToTargetScale = dot(W, View) / PlaneDepth;
			float Length = Leaf * exp2(-clamp(floor(log2(max(ToTargetScale, 1.0)) + LeafHalveBias), 0.0, MaxLeafHalvings));
			float3 Gap = W - OnPlane * ToTargetScale;
			float2 ToTarget = float2(dot(Gap, ScreenRight), dot(Gap, ScreenUp));
			float Half = HalfHeight * ScreenUp.z;
			float LeafSize = LeafCellSize * Length;
			const bool Sprig = RimStyle > 1.5;
			int2 Cell = (int2)floor(Point / LeafSize);
			float Best = -1.0;
			[loop] for (int Y = -2; Y <= 2; ++Y)
			{
				[loop] for (int X = -2; X <= 2; ++X)
				{
					int2 Id = Cell + int2(X, Y);
					uint Hash = ((uint)Id.x * 0x9E3779B9u) ^ ((uint)Id.y * 0x85EBCA6Bu);
					Hash ^= Hash >> 16;
					Hash *= 0x7FEB352Du;
					Hash ^= Hash >> 15;
					float4 Random = float4(Hash & 255u, (Hash >> 8) & 255u, (Hash >> 16) & 255u, Hash >> 24) / 255.0;
					// A leaf has its own fixed place on the tree and its own distance at which it lets go.
					float2 Delta = Point - ((float2)Id + 0.5 + 0.6 * (Random.xy - 0.5)) * LeafSize;
					float2 Inward = ToTarget + Delta * ToTargetScale;
					Inward.y += clamp(-Inward.y, -Half, Half);
					float Distance = max(length(Inward), 0.001);
					Inward /= Distance;
					float Beyond = (Distance - T.w) / Leaf - LeafLetGo - LeafShape.y * (Random.z - 0.5);
					float Size = smoothstep(0.0, LeafGrow, Beyond) * (1.0 - smoothstep(LeafReach - LeafGrow, LeafReach, Beyond));
					Size *= saturate(LeafShape.w) * lerp(0.75, 1.1, Random.w);
					if (Size < 0.2 || Random.w <= Best) continue;
					// It shrinks towards its stalk, on the outer side, so it never floats free.
					Delta += Inward * max(1.0 - Size, 0.0) * 0.5 * Length;
					float Turn = (Sprig ? SprigTurn : LeafTurn) * (2.0 * Random.x - 1.0);
					float2 Tip = float2(Inward.x * cos(Turn) - Inward.y * sin(Turn), Inward.x * sin(Turn) + Inward.y * cos(Turn));
					float2 Blade = float2(dot(Delta, Tip), dot(Delta, float2(-Tip.y, Tip.x))) / (0.5 * Length * Size);
					float FromStalk = 0.5 + 0.5 * Blade.x;
					float SprigHalf = SprigWidth * (1.0 - FromStalk) * (1.0 - SprigNotch * frac(SprigTiers * FromStalk));
					bool Outside = Sprig ? FromStalk <= 0.0 || abs(Blade.y) >= SprigHalf : LeafAspect * abs(Blade.y) + Blade.x * Blade.x >= 1.0;
					if (Outside) continue;
					Best = Random.w;
					LeafTone = 1.0 + LeafShape.z * (Random.y - 0.25 + (Blade.y > 0.0 ? 0.4 : -0.4));
				}
			}
			if (Best >= 0.0) Open = false;
		}
		if (Open) Cut = true;
	}
}
)HLSL");
}
