#pragma once

#include "CoreMinimal.h"


namespace TerrainSetupPrivate
{
	// The painted look of the ground (D43): brush dabs and large colour patches over the tile colour,
	// wider slanted dabs on rock faces. Base: the vertex colour. P: world position. N: vertex normal.
	// Everything is in constants, so tune here and run -run=TerrainSetup.
	inline const TCHAR* GroundPaintCode = TEXT(R"HLSL(
const float GroundCell = 0.62;   // size of one dab's cell on flat ground, in tiles
const float FaceCell = 0.9;      // the same on rock faces
const float Presence = 0.8;      // share of cells that hold a dab
const float FadeStart = 0.04;    // tiles per pixel where dabs start to fade, so far terrain stays calm
const float FadeEnd = 0.14;

float2 G = P.xy / 100.0;
float Footprint = max(length(fwidth(P)) / 100.0, 0.0001);
float Detail = 1.0 - smoothstep(FadeStart, FadeEnd, Footprint);
float Flat = smoothstep(0.55, 0.8, N.z);

// Large patches: warm yellow-green against cool blue-green. Value noise, stretched one way so they lie
// like broad strokes, with finer octaves to break up their edges.
float2 L = float2(dot(G, float2(0.82, 0.57)), dot(G, float2(-0.57, 0.82))) / float2(12.0, 5.0);
float Patch = 0.0;
float Amp = 0.57;
for (int Octave = 0; Octave < 3; ++Octave)
{
    float2 I = floor(L);
    float2 F = frac(L);
    F = F * F * (3.0 - 2.0 * F);
    float V[4];
    for (int K = 0; K < 4; ++K)
    {
        float2 C = I + float2(K % 2, K / 2);
        float3 H = frac(float3(C.x, C.y, C.x) * 0.1031 + Octave * 0.19);
        H += dot(H, H.yzx + 33.33);
        V[K] = frac((H.x + H.y) * H.z);
    }
    Patch += Amp * lerp(lerp(V[0], V[1], F.x), lerp(V[2], V[3], F.x), F.y);
    L = L * 2.3 + 17.7;
    Amp *= 0.5;
}
float3 Tint = lerp(float3(1.0, 1.0, 1.0), float3(1.16, 1.09, 0.87), smoothstep(0.55, 0.66, Patch) * Flat);
Tint = lerp(Tint, float3(0.86, 0.92, 1.05), smoothstep(0.55, 0.66, 1.0 - Patch) * Flat);
if (Detail <= 0.0) return Base * Tint;

// Rock faces are painted on the upright plane they face.
float2 Face = float2(abs(N.x) > abs(N.y) ? P.y : P.x, P.z) / 100.0;

for (int Surface = 0; Surface < 2; ++Surface)
{
    float Weight = Surface == 0 ? Flat : 1.0 - Flat;
    if (Weight <= 0.01) continue;

    float Size = Surface == 0 ? GroundCell : FaceCell;
    float HalfLength = 0.78;
    float HalfWidth = Surface == 0 ? 0.3 : 0.45;
    float2 Q = (Surface == 0 ? G : Face) / Size;
    float2 Cell = floor(Q);
    for (int Y = -1; Y <= 1; ++Y)
    {
        for (int X = -1; X <= 1; ++X)
        {
            float2 C = Cell + float2(X, Y);
            float3 H = frac(float3(C.x, C.y, C.x) * float3(0.1031, 0.1030, 0.0973) + Surface * 0.37);
            H += dot(H, H.yxz + 33.33);
            H = frac((H.xxy + H.yxx) * H.zyx);
            if (frac(H.x * 7.13 + H.y * 3.71) > Presence) continue;

            float2 Center = C + H.xy;
            // Neighbouring dabs lean the same way, turning slowly across the land.
            float2 At = Center * Size;
            float Angle = (Surface == 0 ? 0.6 + 1.3 * sin(At.x * 0.23 + At.y * 0.17) * cos(At.y * 0.31) : 1.0)
                + (H.z - 0.5) * 0.7;
            float2 Dir = float2(cos(Angle), sin(Angle));
            float2 D = Q - Center;
            float Along = dot(D, Dir);
            float Across = dot(D, float2(-Dir.y, Dir.x));
            float U = Along / HalfLength;
            if (abs(U) >= 1.0) continue;

            // Tapered ends and a slightly ragged edge, as a brush leaves them.
            float Edge = HalfWidth * (1.0 - U * U) - abs(Across) + 0.035 * sin(Along * 23.0 + H.x * 40.0);
            float Mask = saturate(Edge * Size / max(Footprint, 0.025) + 0.5);

            float Tone = frac(H.z * 5.17 + H.x);
            float3 Light = Surface == 0 ? float3(1.22, 1.16, 0.9) : float3(1.25, 1.15, 1.03);
            float3 Dark = Surface == 0 ? float3(0.84, 0.9, 0.95) : float3(0.82, 0.84, 1.0);
            float3 Dab = Tone < 0.45 ? Light : (Tone < 0.8 ? Dark : float3(1.07, 1.05, 0.97));
            Tint = lerp(Tint, Dab, Mask * Weight * Detail);
        }
    }
}
return Base * Tint;
)HLSL");
}
