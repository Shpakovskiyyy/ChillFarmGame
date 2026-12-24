#pragma once

#include "CoreMinimal.h"

// The code of the two materials that paint the weather, put into their Custom nodes by -run=SkySetup. Edit it
// here, never in the material editor. A Custom node cannot declare functions, hence the macros and loops.
// WindSetup looks for "WindDrift.xy * CloudSpeed", "WindDrift.xy * ShadowSpeed" and "OnGround" in them.
namespace SkyShader
{
	// M_SkyDome.
	inline const TCHAR* const DomeCode = TEXT(R"HLSL(
// Stylised sky dome: a soft gradient, a toon sun and moon, stars and clouds. Every colour comes from
// MPC_Sky, written by ASkyController, so the sky changes with the light on the ground.

// Tuning. Constants, not material parameters: kept in one place here.
const float GlowStrength = 0.35;   // warm glow around the sun
const float SunRadius = 3.2;       // degrees
const float SunBrightness = 2.6;
const float MoonRadius = 4.2;      // degrees
const float MoonBrightness = 0.8;
const float StarDensity = 110.0;   // star grid cells across the sky radius
const float StarChance = 0.14;     // share of cells with a star
const float StarBrightness = 4.0;
const float CloudCurve = 0.45;     // bends the cloud layer down to the horizon; smaller is flatter
const float CloudScale = 1.7;      // cloud cells per unit of the bent layer
const float CloudSpeed = 0.01;     // cloud drift per unit of wind

#define CFG_HASH(p) frac(sin(dot(p, float2(127.1, 311.7))) * 43758.5453)

float3 Vd = -normalize(CameraVec);
float h = Vd.z;

// Gradient: the horizon colour low, the zenith colour high. The square root keeps the pastel horizon
// band wide, since the camera mostly sees the low sky. It is laid in a few broad washes with uneven,
// soft edges, like gouache, instead of one perfect blend.
float t = saturate(h);
float Wash = sin(Vd.x * 5.0 + Vd.z * 9.0) * sin(Vd.y * 4.0 - Vd.z * 7.0) + 0.5 * sin(Vd.x * 11.0 - Vd.y * 9.0);
float Height = saturate(sqrt(t) + Wash * 0.022 * smoothstep(0.0, 0.1, t));
float Steps = Height * 7.0;
float Washed = (floor(Steps) + smoothstep(0.25, 0.75, frac(Steps))) / 7.0;
float3 Sky = lerp(Horizon.rgb, Zenith.rgb, smoothstep(0.0, 1.0, lerp(Height, Washed, 0.55)));

// Below the horizon (seen past the edge of the map) the sky fades into the ground haze.
Sky = lerp(Sky, Haze.rgb, smoothstep(0.0, -0.08, h));

// Warm glow towards the sun, strongest near the horizon, lingering a little after sunset.
float3 S = normalize(SunDir.xyz);
float SunDot = dot(Vd, S);
float Glow = pow(saturate(SunDot * 0.5 + 0.5), 8.0) * (1.0 - 0.7 * t) * smoothstep(-0.12, 0.05, S.z);
Sky += SunColor.rgb * Glow * GlowStrength;

// Sun: a flat warm disk with a paler heart, in two broad painted halos that breathe slowly.
float AA = 0.06;
float AboveLine = smoothstep(-0.002, 0.002, h);
float SunAngle = degrees(acos(clamp(SunDot, -1.0, 1.0)));
float Breath = 1.0 + 0.03 * sin(Seconds * 0.5);
float Disk = 1.0 - smoothstep(SunRadius - AA, SunRadius + AA, SunAngle);
float Heart = 1.0 - smoothstep(SunRadius * 0.62, SunRadius * 0.8, SunAngle);
float Halo1 = 1.0 - smoothstep(SunRadius * 1.75 * Breath, SunRadius * 1.95 * Breath, SunAngle);
float Halo2 = 1.0 - smoothstep(SunRadius * 2.9 * Breath, SunRadius * 3.4 * Breath, SunAngle);
float SunVis = AboveLine * smoothstep(-0.05, 0.0, S.z);
Sky += SunColor.rgb * (Halo1 * 0.16 + Halo2 * 0.10) * (1.0 - Disk) * SunVis * smoothstep(0.0, 0.08, h);
float3 SunFace = lerp(SunColor.rgb * float3(1.0, 0.86, 0.66), lerp(SunColor.rgb, float3(1.0, 1.0, 1.0), 0.45), Heart);
Sky = lerp(Sky, SunFace * SunBrightness, Disk * SunVis);

// Moon: a disk shaded as a ball lit from the sun's side with a hard terminator, so it shows its phase
// with the lit limb towards the sun. The unlit part keeps a faint tint of the sky.
float3 Mo = normalize(MoonDir.xyz);
float MoonAngle = degrees(acos(clamp(dot(Vd, Mo), -1.0, 1.0)));
float MoonDisk = 1.0 - smoothstep(MoonRadius - AA, MoonRadius + AA, MoonAngle);
float3 Ref = abs(Mo.z) > 0.99 ? float3(1.0, 0.0, 0.0) : float3(0.0, 0.0, 1.0);
float3 Right = normalize(cross(Ref, Mo));
float3 Up = cross(Mo, Right);
float2 Pd = float2(dot(Vd, Right), dot(Vd, Up)) / sin(radians(MoonRadius));
float3 N = Pd.x * Right + Pd.y * Up - sqrt(saturate(1.0 - dot(Pd, Pd))) * Mo;
float Lit = smoothstep(-0.04, 0.04, dot(N, S));
// Flat grey seas and a few craters, and a soft ring of light that grows with the phase.
float Seas = 0.0;
const float3 Spots[6] = { float3(-0.32, 0.30, 0.34), float3(0.02, 0.44, 0.22), float3(0.36, 0.08, 0.20), float3(-0.12, -0.36, 0.17), float3(0.30, -0.46, 0.11), float3(-0.58, -0.14, 0.12) };
for (int Spot = 0; Spot < 6; ++Spot)
{
    Seas = max(Seas, 1.0 - smoothstep(Spots[Spot].z - 0.03, Spots[Spot].z + 0.03, length(Pd - Spots[Spot].xy)));
}
float3 MoonFace = lerp(float3(0.93, 0.93, 0.90), float3(0.50, 0.56, 0.72), Seas) * MoonBrightness;
float3 MoonCol = lerp(Sky * 1.25 + 0.006, MoonFace, Lit);
float MoonVis = AboveLine * smoothstep(-0.05, 0.0, Mo.z);
float MoonHalo = smoothstep(0.0, 0.08, h) * ((1.0 - smoothstep(MoonRadius * 1.5, MoonRadius * 1.75, MoonAngle)) * 0.05
    + (1.0 - smoothstep(MoonRadius * 2.2, MoonRadius * 2.9, MoonAngle)) * 0.035);
Sky += float3(0.62, 0.74, 1.0) * MoonHalo * saturate(MoonDir.w) * Night * MoonVis * (1.0 - MoonDisk);
Sky = lerp(Sky, MoonCol, MoonDisk * MoonVis);

// Stars: one hashed point per cell of a 3D grid around the view direction, a few cells lit, each
// twinkling at its own pace. They fade in with the night and stay off the moon.
float3 Q = Vd * StarDensity;
float3 C = floor(Q);
)HLSL")
	TEXT(R"HLSL(float3 Hs = frac(sin(float3(dot(C, float3(127.1, 311.7, 74.7)), dot(C, float3(269.5, 183.3, 246.1)), dot(C, float3(113.5, 271.9, 124.6)))) * 43758.5453);
float3 F = frac(Q) - 0.5 - (Hs - 0.5) * 0.7;
// Mostly small points, a few big ones.
float StarSize = lerp(0.05, 0.15, Hs.y * Hs.y * Hs.y);
float Star = (1.0 - smoothstep(StarSize, StarSize + 0.05, length(F))) * step(Hs.x, StarChance);
float Twinkle = 0.55 + 0.45 * sin(Seconds * (1.5 + 3.0 * Hs.y) + Hs.z * 6.2831853);
Sky += Star * Twinkle * (0.6 + 0.4 * Hs.y) * StarBrightness * Night * smoothstep(0.02, 0.15, h) * (1.0 - MoonDisk);

// Clouds: painted cumulus. They lie on a layer bent down to the horizon and drift with the wind; every
// cell of the layer may hold one. Each is drawn upright, in its own frame (x along the horizon, y up): a
// row of round puffs on a flat base, shaded in flat tones by how each puff faces the light. No cover, no
// clouds at all.
float Cover = saturate(CloudCover);
float Day = saturate(SunColor.a / 3.0);
float3 CloudLit = lerp(Zenith.rgb * 1.9 + 0.012, lerp(float3(1.0, 1.0, 1.0), SunColor.rgb, 0.35), Day);
CloudLit = lerp(CloudLit, Horizon.rgb * 1.18, Day * (1.0 - saturate(S.z * 4.0)));
// Grey weather lights its clouds less.
CloudLit = lerp(CloudLit, Horizon.rgb * 1.05, smoothstep(0.35, 0.8, Cover) * 0.75);
float3 CloudShade = lerp(CloudLit * 0.70, Zenith.rgb, 0.35);
float3 CloudMid = lerp(CloudShade, CloudLit, 0.55);

if (Cover > 0.001 && h > -0.02)
{
    // Heavy weather closes the sky behind the single clouds with a broad, streaky sheet. In rain nothing
    // shows through it, the sun included.
    float Sheet = smoothstep(0.45, 0.8, Cover);
    float SheetTone = smoothstep(-0.25, 0.25, Wash + sin(Vd.z * 26.0 + Wash * 2.0) * 0.5);
    Sky = lerp(Sky, lerp(CloudShade, CloudMid, 0.35 + 0.4 * SheetTone), Sheet * lerp(0.85, 1.0, smoothstep(0.6, 0.8, Cover)) * smoothstep(-0.02, lerp(0.2, 0.04, Sheet), h));

    float Up01 = max(h, 0.0);
    float2 Layer = Vd.xy / (Up01 + CloudCurve) * CloudScale;
    float2 Drift = WindDrift.xy * CloudSpeed;
    float2 Cell0 = floor(Layer - Drift);
    // How much taller than wide the layer is squeezed here, undone below so puffs look round.
    float Squeeze = (Up01 + CloudCurve) / (1.0 + CloudCurve * Up01);
    float3 KeyDir = S.z > -0.08 ? S : Mo;
    float2 KeyPos = KeyDir.xy / (max(KeyDir.z, 0.0) + CloudCurve) * CloudScale;
    float Presence = saturate(Cover * 1.5);
    float Grow = 1.0 + 0.35 * Cover;

    for (int CY = -1; CY <= 1; ++CY)
    {
        for (int CX = -1; CX <= 1; ++CX)
        {
            float2 Id = Cell0 + float2(CX, CY);
            float3 Hc = float3(CFG_HASH(Id), CFG_HASH(Id + 41.3), CFG_HASH(Id + 87.9));
            if (Hc.x >= Presence) continue;

            float2 Centre = Id + 0.5 + (Hc.yz - 0.5) * 0.6 + Drift;
            float2 Inward = -Centre / max(length(Centre), 0.001);
            float2 Along = float2(-Inward.y, Inward.x);
            float Size = lerp(0.34, 0.60, Hc.y) * Grow;
            float2 D = Layer - Centre;
            float2 Q = float2(dot(D, Along), dot(D, Inward) * Squeeze) / Size;
            Q.y += 0.3;
            if (abs(Q.x) > 1.3 || Q.y < -0.15 || Q.y > 1.3) continue;

            // A hand-drawn wobble, so no outline is a perfect circle.
            Q += 0.022 * float2(sin(Q.y * 17.0 + Hc.x * 60.0), sin(Q.x * 15.0 + Hc.z * 60.0));
            float2 Kd = KeyPos - Centre;
            float2 Light = normalize(normalize(float2(dot(Kd, Along), dot(Kd, Inward) * Squeeze) + 0.0001) * 0.8 + float2(0.0, 0.7));

            // How deep the pixel lies in the cloud, and in copies of it slid away from the light: what a copy
            // leaves bare is lit. The edges of the tones so follow the round outline.
            float3 Deep = -10.0;
            for (int Puff = 0; Puff < 8; ++Puff)
            {
                float2 Hp = float2(CFG_HASH(Id + Puff * 5.7 + 3.1), CFG_HASH(Id + Puff * 9.1 + 11.7));
                // Six along the base, smaller and lower towards the ends, and two for the crown.
                float X = Puff < 6 ? (Puff - 2.5) * 0.33 + (Hp.x - 0.5) * 0.2 : (Puff - 6.5) * 0.5 + (Hp.x - 0.5) * 0.35;
                float R = Puff < 6 ? lerp(0.40, 0.17, saturate(abs(X))) * lerp(0.8, 1.2, Hp.y) : lerp(0.20, 0.33, Hp.y);
                float PuffY = Puff < 6 ? R * lerp(0.75, 0.05, saturate(abs(X))) : lerp(0.42, 0.68, Hp.x);
                float2 Pc = float2(X, PuffY);
                Deep = max(Deep, R - float3(length(Q - Pc), length(Q + Light * 0.15 - Pc), length(Q + Light * 0.36 - Pc)));
            }
)HLSL")
	TEXT(R"HLSL(            // The base is flat, only a little soft.
            float Shape = smoothstep(0.0, 0.015, Deep.x) * smoothstep(-0.015, 0.015, Q.y);
            float3 Colour = lerp(CloudShade, CloudMid, 1.0 - smoothstep(0.0, 0.03, Deep.z));
            Colour = lerp(Colour, CloudLit, 1.0 - smoothstep(0.0, 0.02, Deep.y));
            // Far clouds, low in the sky, sink into its colour.
            Colour = lerp(Colour, Horizon.rgb, 0.6 * (1.0 - smoothstep(0.0, 0.4, h)));
            Sky = lerp(Sky, Colour, Shape * smoothstep(-0.01, 0.09, h));
        }
    }
}

// A little noise against banding in the smooth gradient once it is tonemapped to 8 bits.
float Dither = frac(sin(dot(Pixel, float2(12.9898, 78.233))) * 43758.5453) - 0.5;
return max(Sky * (1.0 + Dither * 0.012), 0.0);
)HLSL");

	// M_PP_Toon: the light bands, cloud shadows, wet ground, ripples, haze, rain, snowfall and lightning.
	inline const TCHAR* const ToonCode = TEXT(R"HLSL(
// Flat light bands with coloured shadows, so surfaces read as flat colour.
// The band comes from the way the surface faces the key light (shape stays readable on slopes and walls);
// cast shadows come from the lit scene colour divided by the base colour, with a low threshold.
// Light direction, band colours and haze come from MPC_Sky (ASkyController), so they follow the day.
float3 Base = Diffuse;
float BaseLum = dot(Base, float3(0.3, 0.59, 0.11));
#define CFG_HASH(p) frac(sin(dot(p, float2(127.1, 311.7))) * 43758.5453)
float3 Result = SceneColor;
float FacingUp = saturate((normalize(Normal).z - 0.5) * 2.0);

// Sky, unlit and emissive surfaces have no base colour in the GBuffer: they keep their own colour, and
// only the rain and the lightning flash at the end draw over them.
if (BaseLum >= 0.0001)
{

    float NdotL = dot(normalize(Normal), normalize(SunDirection));
    float Facing = smoothstep(FacingThreshold - Softness, FacingThreshold + Softness, NdotL);

    // The shadow test is relative to how much sun and moon there is now, so the same threshold finds
    // cast shadows at noon and under a dim moon. With no light up at all everything counts as unshadowed
    // and only the facing bands remain.
    float3 Light = SceneColor / max(Base, 0.001);
    float L = dot(Light, float3(0.3, 0.59, 0.11)) / max(LightScale, 0.05) / max(Exposure, 0.0001);
    float Unshadowed = smoothstep(ShadowThreshold - Softness, ShadowThreshold + Softness, L);
    float Sunward = smoothstep(-Softness, Softness, NdotL) * Unshadowed;

    // Cloud shadows: clusters of round puffs on the ground, the family of the clouds M_SkyDome paints,
    // drifting with MPC_Sky's wind and cover, pushed into the shadow band. They are drawn here rather than
    // as a light function on the sun so they always land in the toon shadow band and cost no lighting pass.
    // The pattern is projected along the key light from a layer above the land, so it slides as the sun
    // goes down. Heavy weather closes the gaps; no cover, no shadows.
    const float CloudLayerHeight = 3000.0; // world units above the origin
    const float ShadowScale = 0.0002;      // cloud cells per world unit: one of 50 tiles
    const float ShadowSpeed = 150.0;       // world units per second per unit of wind
    const float ShadowSoftness = 0.035;    // soft patch edges
    const float ShadowStrength = 0.85;     // how far into the shadow band a cloud pushes
    float Cover = saturate(CloudCover);
    float CloudShadow = 0.0;
    if (Cover > 0.001)
    {
        float3 KeyLight = normalize(SunDirection);
        float2 CloudPos = WorldPos.xy + KeyLight.xy / max(KeyLight.z, 0.25) * max(CloudLayerHeight - WorldPos.z, 0.0);
        CloudPos = (CloudPos - fmod(WindDrift.xy * ShadowSpeed, 1000000.0)) * ShadowScale;
        CloudPos += 0.12 * sin(CloudPos.yx * 2.1);
        float2 CloudCell = floor(CloudPos - 0.5);
        for (int CloudIndex = 0; CloudIndex < 4; ++CloudIndex)
        {
            float2 CloudId = CloudCell + float2(CloudIndex & 1, CloudIndex >> 1);
            if (CFG_HASH(CloudId) >= Cover * 1.5) continue;
            float2 FromCloud = CloudPos - CloudId - 0.5;
            float CloudSize = lerp(0.7, 1.0, CFG_HASH(CloudId + 41.3));
            for (int Puff = 0; Puff < 5; ++Puff)
            {
                float2 PuffHash = float2(CFG_HASH(CloudId + Puff * 5.7 + 3.1), CFG_HASH(CloudId + Puff * 9.1 + 11.7));
                float2 PuffCentre = float2((Puff - 2) * 0.13, (PuffHash.x - 0.5) * 0.24) * CloudSize;
                float PuffRadius = lerp(0.12, 0.20, PuffHash.y) * CloudSize;
                CloudShadow = max(CloudShadow, 1.0 - smoothstep(-ShadowSoftness, ShadowSoftness, length(FromCloud - PuffCentre) - PuffRadius));
            }
        }
        CloudShadow = max(CloudShadow, smoothstep(0.6, 0.9, Cover));
    }
    Sunward *= 1.0 - CloudShadow * ShadowStrength;

    float3 MidColor = lerp(ShadowColor, LitColor, MidMix);
    float3 Band = lerp(ShadowColor, lerp(MidColor, LitColor, Facing), Sunward);
    // Lightning: for a moment everything falls into the lit band, brighter than day.
    Band = lerp(Band, LitColor * 1.8, saturate(Rain.w));

)HLSL")
	TEXT(R"HLSL(    // Lamps and fires. Their light is what the surface gets beyond the most the sun, the moon and the sky can
    // give now, as two flat pools of its own colour. Only warm light counts, and only near by: height fog over a dark
    // surface looks like light too.
    const float KeyRadiance = 3.1;     // sun or moon on a surface facing it, for a light scale of 1
    const float SkyRadiance = 1.5;     // the sky and what bounces, for a light scale of 1
    const float NightRadiance = 0.12;  // what is left without a sun or a moon
    const float LampFadeStart = 5000.0;
    const float LampFadeEnd = 8000.0;
    float3 Radiance = Light / max(Exposure, 0.0001);
    float Brightest = max(max(Radiance.r, Radiance.g), max(Radiance.b, 0.0001));
    float Warm = smoothstep(0.25, 0.55, (Radiance.r - Radiance.b) / Brightest);
    float Beyond = dot(Radiance, float3(0.3, 0.59, 0.11)) - (KeyRadiance + SkyRadiance) * LightScale - NightRadiance;
    float LampPool = 0.30 * smoothstep(0.10, 0.22, Beyond) + 0.38 * smoothstep(0.75, 1.05, Beyond);
    LampPool *= Warm * smoothstep(0.01, 0.03, BaseLum) * (1.0 - smoothstep(LampFadeStart, LampFadeEnd, Depth));
    // By day the pools fade out, and lightning outshines them.
    LampPool *= saturate(1.5 - 2.0 * LightScale) * (1.0 - saturate(Rain.w));
    Band += Radiance / Brightest * LampPool;

    // Wet ground: surfaces facing up darken and deepen their colour, the way watered farmland does
    // (122,80,54 to 86,58,44), so tiles, crops and props all get wet without their own materials.
    float3 WetBase = Base * lerp(float3(1.0, 1.0, 1.0), float3(0.68, 0.71, 0.80), saturate(Wetness) * FacingUp);
    float3 Toon = WetBase * Band * Exposure;

    // Drops landing: a small fleck that jumps up and is gone. Rings belong to standing water, so only the
    // water and the puddles draw them (RainRippleShader.h). A storm has more of them, bigger, softer
    // and smeared each its own way.
    const float SplashCell = 48.0;     // world units
    float Heavy = smoothstep(0.65, 1.0, Rain.x);
    float SplashTime = lerp(0.14, 0.22, Heavy);     // seconds a fleck lasts
    const float SplashFadeStart = 1200.0;
    const float SplashFadeEnd = 2800.0;
    float SplashFleck = 0.0;
)HLSL")
	TEXT(R"HLSL(    if (Rain.x > 0.001 && Depth < SplashFadeEnd)
    {
        for (int Grid = 0; Grid < 4; ++Grid)
        {
            float2 SplashUV = WorldPos.xy / SplashCell + Grid * float2(0.47, 0.53);
            float2 SplashId = floor(SplashUV) + Grid * 61.0;
            float SplashClock = Seconds + CFG_HASH(SplashId) * 7.0;
            float SplashCycle = fmod(floor(SplashClock), 97.0);
            float SplashAge = frac(SplashClock) / SplashTime;
            if (SplashAge > 1.0 || CFG_HASH(SplashId + SplashCycle * 3.7 + 57.0) > (Grid < 2 ? 0.7 * saturate(Rain.x) : 0.6 * Heavy)) continue;
            float2 SplashCentre = 0.2 + 0.6 * float2(CFG_HASH(SplashId + SplashCycle * 13.1), CFG_HASH(SplashId + SplashCycle * 7.3 + 31.0));
            float2 ToDrop = (frac(SplashUV) - SplashCentre) * SplashCell;
            float Smear = CFG_HASH(SplashId + SplashCycle * 2.3) * 6.2831853;
            float FromDrop = length(ToDrop + 0.45 * Heavy * dot(ToDrop, float2(cos(Smear), sin(Smear))) * float2(cos(Smear), sin(Smear)));
            float FleckSize = lerp(1.6, 3.2, SplashAge) * (1.0 + 0.8 * Heavy * CFG_HASH(SplashId + SplashCycle * 4.1));
            SplashFleck = max(SplashFleck, (1.0 - smoothstep(FleckSize * lerp(0.5, 0.15, Heavy), FleckSize, FromDrop)) * (1.0 - SplashAge));
        }
    }

    // Only on the ground: flat tile tops lie on whole levels above the grid's origin (MPC_Sky's Ground),
    // so a pixel a few cm off every level is a bed, a crate or a canopy, where no water would gather.
    float LevelOffset = frac((WorldPos.z - Ground.x) / max(Ground.y, 1.0)) * max(Ground.y, 1.0);
    float OnGround = Ground.y > 0.0 ? 1.0 - smoothstep(2.0, 5.0, min(LevelOffset, Ground.y - LevelOffset)) : 1.0;
    float Splash = SplashFleck * FacingUp * OnGround * (1.0 - smoothstep(SplashFadeStart, SplashFadeEnd, Depth));
    Toon = lerp(Toon, (LitColor * 1.1 + 0.15) * Exposure, Splash * 0.45);

    // Stylised distance haze: the toon image replaces the scene's own height fog, so the haze is added
    // here, in the same colour as the fog on the sky, and it grows smoothly with distance.
    float Haze = smoothstep(HazeStart, HazeEnd, Depth) * HazeMax;
    Toon = lerp(Toon, HazeColor * Exposure, Haze);

    Result = lerp(SceneColor, Toon, Strength);
}

// Rain: brush strokes in screen space, two layers of size and speed for depth, few and bold. Each is
// thin at the tail and round at the head. They lean with the cross wind (Rain.y) and brighten what is
// behind them, so they stay faint at night.
float RainAmount = saturate(Rain.x);
if (RainAmount > 0.001)
{
    float ViewHeight = Pixel.y / max(ScreenUV.y, 0.0001);
    float RainStreaks = 0.0;
    for (int Layer = 0; Layer < 2; ++Layer)
    {
        float Columns = 42.0 + 34.0 * Layer;   // streak columns per screen height
        float2 Cell = Pixel / ViewHeight * Columns;
        Cell.x += Cell.y * Rain.y;
        float Column = floor(Cell.x);
        float ColumnSeed = CFG_HASH(float2(Column, Layer * 19.0));
        float Along = Cell.y / 7.0 - Seconds * (1.9 + 0.7 * Layer + ColumnSeed) + ColumnSeed * 13.0;
        float Present = step(CFG_HASH(float2(Column, fmod(floor(Along), 509.0)) + Layer * 7.0), 0.20 * RainAmount + 0.03);
        // 0 at the tail, 1 at the head: strokes fall down the screen, so the head is the far end.
        float Stroke = frac(Along) / 0.45;
        float Thick = 0.10 * smoothstep(0.0, 0.8, Stroke) * (1.0 - smoothstep(0.92, 1.0, Stroke));
        float Across = 1.0 - smoothstep(Thick * 0.6, Thick + 0.02, abs(frac(Cell.x) - 0.5));
        RainStreaks = max(RainStreaks, Present * step(Stroke, 1.0) * Across * step(0.004, Thick) * (0.9 - 0.3 * Layer));
    }
    Result = lerp(Result, Result * 1.35 + HazeColor * Exposure * 0.30, RainStreaks * RainAmount * 0.6);
}

// Snow: round flakes that hang in the world, not on the screen. Each layer is a shell of world-space cells
)HLSL")
	TEXT(R"HLSL(// at one distance from the camera, with a flake somewhere in most of them, sinking, swaying and carried by
// the wind. So they move past properly when the camera turns or walks, and hide behind what is nearer.
float SnowAmount = saturate(Rain.z);
if (SnowAmount > 0.001)
{
    float3 ToPixel = WorldPos - Cam;
    float PixelDistance = length(ToPixel);
    float3 Ray = ToPixel / max(PixelDistance, 0.001);
    float Flakes = 0.0;
    float Shell = 220.0;
    for (int Layer = 0; Layer < 5; ++Layer)
    {
        float CellSize = Shell * 0.085;
        float3 Moved = float3(WindDrift.xy * 45.0, -Seconds * (70.0 + 12.0 * Layer));
        float3 At = Cam + Ray * Shell - Moved;
        float3 Id = floor(At / CellSize);
        float3 H = frac(Id * float3(0.1031, 0.1030, 0.0973) + Layer * 0.137);
        H += dot(H, H.yzx + 33.33);
        H = frac((H.xxy + H.yzz) * H.zyx);
        float3 Sway = float3(sin(Seconds * (0.9 + H.x) + H.y * 6.28), cos(Seconds * (0.7 + H.y) + H.z * 6.28), 0.0) * 0.14;
        float3 Flake = (Id + 0.5 + (H - 0.5) * 0.4 + Sway) * CellSize + Moved - Cam;
        float FlakeDistance = max(dot(Flake, Ray), 1.0);
        float Away = length(Flake - Ray * FlakeDistance);
        float Radius = CellSize * lerp(0.035, 0.085, H.z * H.z);
        // Fades out before its cell leaves the shell, so nothing pops.
        float Near = 1.0 - smoothstep(0.25, 0.55, abs(length(Flake) - Shell) / CellSize);
        float Here = step(H.x, 0.75 * SnowAmount) * step(FlakeDistance, PixelDistance);
        Flakes = max(Flakes, (1.0 - smoothstep(Radius * 0.7, Radius, Away)) * Near * Here * (1.0 - 0.1 * Layer));
        Shell *= 1.7;
    }
    Result = lerp(Result, (LitColor * 1.12 + 0.03) * Exposure, Flakes * 0.92);
}

// The lightning flash brightens the whole screen for a moment, sky included.
Result *= 1.0 + 1.2 * saturate(Rain.w);
return Result;
)HLSL");
}
