#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SkyMath.h"
#include "WeatherRules.h"
#include "SkyController.generated.h"

class ADirectionalLight;
class AExponentialHeightFog;
class ASkyLight;
class UDirectionalLightComponent;
class UMaterialParameterCollection;
class UPostProcessComponent;
class USoundBase;
struct FWeatherLook;
class UStaticMeshComponent;
class USkyLookData;
struct FSkyLookSample;


// Names in MPC_Sky. Every material that follows the sky reads these, so they change together.
namespace SkyParameters
{
	// Vectors towards the sun and the moon (xyz). Sun w: elevation in degrees. Moon w: lit share of the disk.
	inline const FName SunDirection(TEXT("SunDirection"));
	inline const FName MoonDirection(TEXT("MoonDirection"));

	// The light the toon bands use: the sun by day, the moon by night, never below the horizon.
	inline const FName LightDirection(TEXT("LightDirection"));

	// Linear colours. SunColor w: sun intensity in lux.
	inline const FName SunColor(TEXT("SunColor"));
	inline const FName ZenithColor(TEXT("ZenithColor"));
	inline const FName HorizonColor(TEXT("HorizonColor"));
	inline const FName HazeColor(TEXT("HazeColor"));
	inline const FName ShadowTint(TEXT("ShadowTint"));

	// The toon lit band's colour. w: the sun's and moon's light together as a share of the noon sun
	// (ReferenceLux), so the toon material can find cast shadows at any hour.
	inline const FName LitTint(TEXT("LitTint"));
	inline constexpr float ReferenceLux = 8.f;

	// x solar hour (0..24, sunrise 6), y clock hour (6..26), z year fraction, w moon phase.
	inline const FName Time(TEXT("Time"));

	// 0 by day, 1 at full night: stars, lit windows.
	inline const FName Night(TEXT("Night"));

	// Weather. Wind: xy direction, z speed. Wetness: how wet the ground looks, 0..1.
	inline const FName CloudCover(TEXT("CloudCover"));
	inline const FName Wind(TEXT("Wind"));
	inline const FName Wetness(TEXT("Wetness"));
	inline const FName Snow(TEXT("Snow"));

	// x how hard it rains on screen (0..1), y the streaks' screen slant, w a lightning flash (1 at the
	// strike, fading in a few frames).
	inline const FName Rain(TEXT("Rain"));
}


// Moves the sun and the moon and colours the light, the fog and the sky through the farm's day.
//
// One per level. It only reads the clock (UDayCycleSubsystem) and the look (USkyLookData): the sun's
// path and the calendar are SkyMath and FarmCalendar, so they are tested without a world. Each frame it
// sets the level's sun, sky light and height fog, its own moon light and exposure, writes MPC_Sky,
// and keeps its sky dome around the camera.
// Exposure is manual: the look's exposure curve decides how dark the night is.
//
// Without a day cycle (the editor) it shows PreviewDay at PreviewTimeOfDay01.
UCLASS()
class CHILLFARMGAME_API ASkyController : public AActor
{
	GENERATED_BODY()

public:
	ASkyController();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	// The moment the sky shows now: the day cycle's in play, the preview's otherwise.
	FSkyTime GetSkyTime() const;

public:
	// Empty uses the built-in palette (the class default object).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky")
	TObjectPtr<USkyLookData> Look;

	// MPC_Sky. Empty only skips the materials; the lights still follow the day.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky")
	TObjectPtr<UMaterialParameterCollection> Parameters;

	// The level's sun. Empty finds the level's first directional light. Made movable: it turns all day.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky")
	TObjectPtr<ADirectionalLight> Sun;

	// Empty finds the level's sky light.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky")
	TObjectPtr<ASkyLight> SkyLight;

	// Empty finds the level's height fog.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky")
	TObjectPtr<AExponentialHeightFog> Fog;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sky")
	TObjectPtr<UDirectionalLightComponent> Moon;

	// The stylised sky (M_SkyDome on it): drawn as sky, so the real-time sky light captures it and the
	// ambient light takes its colours. In play it is centred on the camera; in the editor on this actor.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sky")
	TObjectPtr<UStaticMeshComponent> Dome;

	// Must stay beyond everything drawn, the haze end included (M_PP_Toon HazeEnd, 16,000).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky", meta = (ClampMin = "20000"))
	float DomeRadius = 400000.f;

	// In play the weather (UWeatherSubsystem) decides the clouds and the wind through the look's
	// WeatherLooks. Without it (the editor) the sky shows this weather and wind direction.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Preview")
	EWeatherType PreviewWeather = EWeatherType::Clear;

	// World yaw the wind blows towards in the preview, in degrees.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Preview")
	float PreviewWindYaw = 30.f;

	// How wet the ground looks in the preview, 0..1.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Preview", meta = (ClampMin = "0", ClampMax = "1"))
	float PreviewWetness = 0.f;

	// Played a moment after each lightning strike, if set.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weather")
	TObjectPtr<USoundBase> ThunderSound;

	// Unbound, with only exposure and lens flares (off: the dome's sun is drawn, not a light source to
	// flare), so it blends with the level's post-process volume and its toon material.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sky")
	TObjectPtr<UPostProcessComponent> Exposure;

	// Shift on top of the look's exposure curve, in stops, to tune a level without editing the look.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky")
	float ExposureOffset = 0.f;

	// Moves the level's lights in the editor too, to the preview moment.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Preview")
	bool bPreviewInEditor = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Preview", meta = (ClampMin = "1"))
	int32 PreviewDay = 1;

	// 0 is 6:00, 1 is 2:00 the next night.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Preview", meta = (ClampMin = "0", ClampMax = "1"))
	float PreviewTimeOfDay01 = 0.35f;

private:
	// The weather the sky shows this frame.
	struct FSkyWeather
	{
		FWeatherNow Now;
		float WindYaw = 0.f;
		float Wetness = 0.f;
	};

	const USkyLookData& GetLook() const;
	FSkyWeather GetSkyWeather() const;
	void FindLevelActors();
	void Apply(float InDeltaSeconds);
	void ApplyLights(const FSkyTime& InTime, const FSkyLookSample& InLook);
	void ApplyParameters(const FSkyTime& InTime, const FSkyLookSample& InLook, const FSkyWeather& InWeather, const FWeatherLook& InWeatherLook) const;
	void UpdateLightning(float InDeltaSeconds, float InStrikesPerMinute);
	float GetRainSlant(const FSkyWeather& InWeather, const FWeatherLook& InWeatherLook) const;
	void UpdateDome();

	// Lightning: the flash now (1 at a strike), seconds to the next strike, seconds to the pending
	// thunder (negative when none).
	float Flash = 0.f;
	float NextStrikeSeconds = 0.f;
	float ThunderSeconds = -1.f;
};
