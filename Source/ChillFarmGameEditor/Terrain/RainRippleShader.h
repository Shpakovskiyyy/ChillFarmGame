#pragma once

#include "CoreMinimal.h"


namespace RainRippleShader
{
	// Rain on standing water, for the water sheet and the puddles. Each drop sends out a short train of
	// waves that spreads, flattens and passes through its neighbours. Returns how far the surface tilts
	// towards the horizon (above 0, catches the pale sky) or towards the viewer (below 0, shows the dark
	// water), so the caller can shade it in its own colours. 0 without rain.
	inline const TCHAR* const RippleCode = TEXT(R"HLSL(
// P: world position. T: time. Rain: MPC_Sky's (x: amount). Scale: 1 on open water, smaller in puddles.
#define CFG_RIPPLE_HASH(p) frac(sin(dot(p, float2(127.1, 311.7))) * 43758.5453)
const float WaveLength = 11.0;       // cm from crest to crest at scale 1
const float Reach = 0.33;            // how far a ring runs, in cells: it must fade inside its own cell
const float PixelsPerWave = 5.0;     // waves never get thinner than this on screen, so they do not shimmer
const float FarPixel = 5.0;          // cm per pixel at which the ripples are gone

float Amount = saturate(Rain.x);
if (Amount <= 0.001) return 0.0;
float3 FromCamera = Parameters.WorldPosition_CamRelative;
float PixelSize = length(FromCamera) * 2.0 / max(ResolvedView.ViewToClip[1][1] * ResolvedView.ViewSizeAndInvSize.y, 1.0);
float Visible = 1.0 - smoothstep(FarPixel * 0.4, FarPixel, PixelSize);
if (Visible <= 0.0) return 0.0;

float2 Slope = 0.0;
for (int Grid = 0; Grid < 3; ++Grid)
{
    // Three turned grids of different sizes, so no rows show.
    float Cell = (Grid == 0 ? 210.0 : Grid == 1 ? 160.0 : 120.0) * Scale;
    float Rate = (Grid == 0 ? 0.55 : Grid == 1 ? 0.7 : 0.9) / sqrt(Scale);
    float2 Turn;
    sincos(Grid * 0.6, Turn.y, Turn.x);
    float2 UV = float2(P.x * Turn.x - P.y * Turn.y, P.x * Turn.y + P.y * Turn.x) / Cell + Grid * float2(0.47, 0.53);
    float2 Id = floor(UV) + Grid * 61.0;
    float Time = T * Rate + CFG_RIPPLE_HASH(Id) * 7.0;
    float Cycle = fmod(floor(Time), 97.0);
    float Phase = frac(Time);
    if (CFG_RIPPLE_HASH(Id + Cycle * 3.7 + 57.0) > 0.85 * Amount) continue;

    float Drop = 0.6 + 0.4 * CFG_RIPPLE_HASH(Id + Cycle * 5.3 + 9.0);
    float2 Centre = 0.38 + 0.24 * float2(CFG_RIPPLE_HASH(Id + Cycle * 13.1), CFG_RIPPLE_HASH(Id + Cycle * 7.3 + 31.0));
    float2 Away = (frac(UV) - Centre) * Cell;
    float Distance = max(length(Away), 0.01);

    // The train rides on a front that slows a little, and its waves lengthen as they go.
    float Front = (1.0 - pow(1.0 - Phase, 1.35)) * Reach * Cell;
    float Wave = WaveLength * Scale * (0.75 + 0.6 * Phase) * (0.8 + 0.2 * Drop);
    Wave = min(max(Wave, PixelSize * PixelsPerWave), Cell * 0.13);
    float Along = (Distance - Front) / Wave;
    float Train = (Along + 0.45) / 0.8;
    float Height = Drop * (1.0 - Phase) * smoothstep(0.0, 0.06, Phase);
    float2 Local = Away / Distance * sin(Along * 6.2831853) * exp(-Train * Train) * Height;
    Slope += float2(Local.x * Turn.x + Local.y * Turn.y, Local.y * Turn.x - Local.x * Turn.y);
}

// Seen from the camera, wherever it looks from: a slope facing away mirrors the horizon.
float2 View = FromCamera.xy / max(length(FromCamera), 1.0);
View = View / max(length(View), 0.3) + float2(0.15, 0.1);
return dot(Slope, View) * Visible;
)HLSL");
}
