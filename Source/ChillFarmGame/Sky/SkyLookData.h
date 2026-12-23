#pragma once

#include "CoreMinimal.h"
#include "Curves/CurveFloat.h"
#include "Curves/CurveLinearColor.h"
#include "Engine/DataAsset.h"
#include "SkyMath.h"
#include "WeatherRules.h"
#include "SkyLookData.generated.h"


// What a kind of weather does to the sky. Blended by the weather's transition (FWeatherNow).
USTRUCT(BlueprintType)
struct FWeatherLook
{
	GENERATED_BODY()

	// Share of the sky under cloud, for the dome's clouds and the cloud shadows on the ground.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weather", meta = (ClampMin = "0", ClampMax = "1"))
	float CloudCover = 0.3f;

	// 1 is a light breeze; the materials turn it into drift speeds and the rain's slant.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weather", meta = (ClampMin = "0"))
	float WindSpeed = 1.f;

	// How much of the sun and moon gets through. Below 1 the light also goes flat: the shadow band
	// moves towards the lit band, as under an overcast sky.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weather", meta = (ClampMin = "0", ClampMax = "1"))
	float LightScale = 1.f;

	// Greys the sky, the light and the toon bands, 0..1.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weather", meta = (ClampMin = "0", ClampMax = "1"))
	float Desaturation = 0.f;

	// Multiplies the fog density.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weather", meta = (ClampMin = "0"))
	float FogScale = 1.f;

	// Turns the horizon and the haze towards a pale grey, 0..1.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weather", meta = (ClampMin = "0", ClampMax = "1"))
	float FogPaleness = 0.f;

	// How hard it rains on screen, 0..1. Only while it rains: the weather blends in from Cloudy (none).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weather", meta = (ClampMin = "0", ClampMax = "1"))
	float RainAmount = 0.f;

	// How thick the flakes fall on screen, 0..1.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weather", meta = (ClampMin = "0", ClampMax = "1"))
	float SnowAmount = 0.f;

	// Lightning strikes per real minute while it rains; 0 for none.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weather", meta = (ClampMin = "0"))
	float LightningPerMinute = 0.f;
};


// The look of the sky and its lights at one moment, read off USkyLookData's curves.
struct FSkyLookSample
{
	FLinearColor SunColor = FLinearColor::White;
	float SunIntensity = 0.f;

	FLinearColor MoonColor = FLinearColor::White;
	float MoonIntensity = 0.f;

	FLinearColor SkyLightColor = FLinearColor::White;
	float SkyLightIntensity = 1.f;

	FLinearColor ZenithColor = FLinearColor::Blue;
	FLinearColor HorizonColor = FLinearColor::White;
	FLinearColor HazeColor = FLinearColor::White;
	FLinearColor ShadowTint = FLinearColor::Blue;
	FLinearColor LitTint = FLinearColor::White;

	float FogDensity = 0.02f;
	float ExposureBias = 0.f;
};


// How the sky looks through the day: every colour and intensity as a curve, chosen by eye, not by
// physics.
//
// The curves are keyed on the solar hour (SkyMath, FSkyTime::SolarHour): 6 is always sunrise, 12 noon,
// 18 sunset, 0 and 24 the middle of the night, whatever the season. Author them like an equinox day;
// the season only moves when those moments happen on the clock. Keep the 0 and 24 keys equal, the
// night wraps around.
//
// The class default object has a working warm palette, so a level plays before any asset is made.
UCLASS(BlueprintType)
class CHILLFARMGAME_API USkyLookData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	USkyLookData();

	// Reads every curve at a solar hour (0..24), as authored.
	FSkyLookSample SampleCurves(float InSolarHour) const;

	// The look at a moment of the farm: the curves at its solar hour, with the moonlight scaled by the
	// phase and faded out while the moon is below the horizon, and the night's ambient and toon bands
	// dimmed when there is little moon.
	FSkyLookSample Sample(const FSkyTime& InTime) const;

	// The weather's look at a moment, blended from its From look to its To look. Clear weather's cloud cover
	// is scaled by the day's cloudiness.
	FWeatherLook GetWeatherLook(const FWeatherNow& InWeather) const;
	FWeatherLook GetWeatherLook(EWeatherType InType) const;

	// Turns a moment's look towards the weather's: dimmer, flatter, greyer light and denser, paler fog.
	static void ApplyWeather(FSkyLookSample& InOutLook, const FWeatherLook& InWeather);

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Path")
	FSkySunPath SunPath;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sun")
	FRuntimeCurveLinearColor SunColor;

	// In lux. The level's look was tuned around 8 at noon (D15).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sun")
	FRuntimeFloatCurve SunIntensity;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Moon")
	FRuntimeCurveLinearColor MoonColor;

	// In lux, for a full moon above the horizon. Scaled down by the phase and faded out as the moon sets.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Moon")
	FRuntimeFloatCurve MoonIntensity;

	// Share of the full moon's light a new moon still gives (the night sky's own glow).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Moon", meta = (ClampMin = "0", ClampMax = "1"))
	float NewMoonLight = 0.08f;

	// Share of the night's ambient light left at new moon. 1 makes the phase change only the moonlight.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Moon", meta = (ClampMin = "0", ClampMax = "1"))
	float NewMoonAmbient = 0.55f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ambient")
	FRuntimeCurveLinearColor SkyLightColor;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ambient")
	FRuntimeFloatCurve SkyLightIntensity;

	// Top of the sky dome (step 2), written to MPC_Sky.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky")
	FRuntimeCurveLinearColor ZenithColor;

	// Bottom of the sky dome, written to MPC_Sky.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky")
	FRuntimeCurveLinearColor HorizonColor;

	// The height fog and the toon material's distance haze, one colour so the ground and the horizon meet.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky")
	FRuntimeCurveLinearColor HazeColor;

	// The toon material's coloured shadow band: cool at noon, rose at dusk, deep blue at night.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky")
	FRuntimeCurveLinearColor ShadowTint;

	// The toon material's lit band. The toon image is base colour times a band colour, not the scene's
	// own light, so this and ShadowTint are what make the night dark and the evening warm.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky")
	FRuntimeCurveLinearColor LitTint;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fog")
	FRuntimeFloatCurve FogDensity;

	// Manual exposure compensation in stops. Exposure is never automatic: the curve decides how dark the
	// night reads, not the eye adaptation.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Exposure")
	FRuntimeFloatCurve ExposureBias;

	// A weather missing here looks like the FWeatherLook defaults.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weather")
	TMap<EWeatherType, FWeatherLook> WeatherLooks;
};
