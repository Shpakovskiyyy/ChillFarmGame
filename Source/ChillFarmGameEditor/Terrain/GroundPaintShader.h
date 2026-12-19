#pragma once

#include "CoreMinimal.h"


namespace TerrainSetupPrivate
{
	// The painted look of the ground (D43): brush dabs and large colour patches over the tile colour,
	// pebbles on bare earth and strata on rock faces. Base: the vertex colour. P: world position. N: vertex normal.
	// Everything is in constants, so tune here and run -run=TerrainSetup.
	inline const TCHAR* GroundPaintCode = TEXT(R"HLSL(
const float GroundCell = 0.62;   // size of one dab's cell on flat ground, in tiles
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

// Three surfaces, three looks. Grass keeps the brush dabs; bare earth gets small pebbles; walls get strata.
// The vertex colour tells earth from grass: grass is greener than red.
float Dirt = smoothstep(-0.01, 0.07, Base.r - Base.g);
float Grass = Flat * (1.0 - Dirt);
float Earth = Flat * Dirt;
float Wall = 1.0 - Flat;

// Rock faces are read on the upright plane they face.
float2 Face = float2(abs(N.x) > abs(N.y) ? P.y : P.x, P.z) / 100.0;

if (Wall > 0.01)
{
    // Layers of rock, tilted a little and wavy, each its own tone with a dark seam where it meets the next.
    float Wob = 0.35 * sin(Face.x * 1.9 + 1.3) + 0.18 * sin(Face.x * 5.3) + 0.5 * sin(Face.x * 0.7);
    float V = Face.y * 4.0 + Wob;
    float Band = floor(V);
    float3 H = frac(Band * float3(0.1031, 0.1030, 0.0973));
    H += dot(H, H.yzx + 33.33);
    float R = frac((H.x + H.y) * H.z);
    float3 BandTone = lerp(float3(0.82, 0.83, 0.94), float3(1.2, 1.12, 0.95), R);
    float Seam = 1.0 - smoothstep(0.0, 0.07 + Footprint * 4.0, frac(V));
    BandTone *= lerp(1.0, 0.7, Seam);
    float StrataDetail = 1.0 - smoothstep(0.10, 0.35, Footprint);
    Tint = lerp(Tint, BandTone, Wall * StrataDetail);
}

if (Earth > 0.01)
{
    // Small pebbles: sparse round-ish stones, lighter or darker than the earth, no brush strokes.
    const float PebbleCell = 0.45;
    float2 Q = G / PebbleCell;
    float2 Cell = floor(Q);
    for (int Y = -1; Y <= 1; ++Y)
    {
        for (int X = -1; X <= 1; ++X)
        {
            float2 C = Cell + float2(X, Y);
            float3 H = frac(float3(C.x, C.y, C.x) * float3(0.1031, 0.1030, 0.0973) + 0.61);
            H += dot(H, H.yxz + 33.33);
            H = frac((H.xxy + H.yxx) * H.zyx);
            if (frac(H.x * 5.3 + H.y * 2.9) > 0.55) continue;

            float2 Center = C + 0.2 + 0.6 * H.xy;
            float Rx = (0.2 + 0.12 * H.z) * PebbleCell;
            float Ry = Rx * 0.65;
            float2 E = (Q - Center) * PebbleCell / float2(Rx, Ry);
            float Mask = saturate(-(length(E) - 1.0) * Ry / max(Footprint, 0.02) + 0.5);
            float3 Stone = H.z < 0.5 ? float3(1.16, 1.1, 1.02) : float3(0.8, 0.78, 0.82);
            Tint = lerp(Tint, Stone, Mask * Earth * Detail * 0.9);
        }
    }
}

if (Grass > 0.01)
{
    float HalfLength = 0.78;
    float HalfWidth = 0.3;
    float2 Q = G / GroundCell;
    float2 Cell = floor(Q);
    for (int Y = -1; Y <= 1; ++Y)
    {
        for (int X = -1; X <= 1; ++X)
        {
            float2 C = Cell + float2(X, Y);
            float3 H = frac(float3(C.x, C.y, C.x) * float3(0.1031, 0.1030, 0.0973));
            H += dot(H, H.yxz + 33.33);
            H = frac((H.xxy + H.yxx) * H.zyx);
            if (frac(H.x * 7.13 + H.y * 3.71) > Presence) continue;

            float2 Center = C + H.xy;
            // Neighbouring dabs lean the same way, turning slowly across the land.
            float2 At = Center * GroundCell;
            float Angle = 0.6 + 1.3 * sin(At.x * 0.23 + At.y * 0.17) * cos(At.y * 0.31) + (H.z - 0.5) * 0.7;
            float2 Dir = float2(cos(Angle), sin(Angle));
            float2 D = Q - Center;
            float Along = dot(D, Dir);
            float Across = dot(D, float2(-Dir.y, Dir.x));
            float U = Along / HalfLength;
            if (abs(U) >= 1.0) continue;

            // Tapered ends and a slightly ragged edge, as a brush leaves them.
            float Edge = HalfWidth * (1.0 - U * U) - abs(Across) + 0.035 * sin(Along * 23.0 + H.x * 40.0);
            float Mask = saturate(Edge * GroundCell / max(Footprint, 0.025) + 0.5);

            float Tone = frac(H.z * 5.17 + H.x);
            float3 Dab = Tone < 0.45 ? float3(1.22, 1.16, 0.9) : (Tone < 0.8 ? float3(0.84, 0.9, 0.95) : float3(1.07, 1.05, 0.97));
            Tint = lerp(Tint, Dab, Mask * Grass * Detail);
        }
    }
}
return Base * Tint;
)HLSL");
}
