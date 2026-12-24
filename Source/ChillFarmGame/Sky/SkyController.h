#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SkyMath.h"
#include "SkyMood.h"
#include "WeatherRules.h"
#include "WindRules.h"
#include "SkyController.generated.h"

class ADirectionalLight;
class AExponentialHeightFog;
class ASkyLight;
class UDirectionalLightComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UMaterialParameterCollection;
class UMaterialParameterCollectionInstance;
class UPostProcessComponent;
class USoundBase;
struct FStreamableHandle;
struct FWeatherLook;
class UStaticMeshComponent;
class USkyLookData;
class UWindGustComponent;
class USkyMoodComponent;
class USnowTrailComponent;
struct FSkyLookSample;


// Collections end with an unused vector, Reserved (CollectionReserved). On UE 5.8 the sky dome came out
// black whenever it read the last vector of MPC_Sky, in game and with every view flag off; one spare
// vector after it was enough to bring the sky back. The wind setup keeps Reserved last in both.
inline const FName CollectionReserved(TEXT("Reserved"));

// Names in MPC_Sky. Every material that follows the sky reads these, so they change together.
// Only what the sky dome and the lighting read lives here; what only the ground and the plants read
// goes in MPC_World (WorldParameters), which keeps the sky's collection small.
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

	// Weather. Wetness: how wet the ground looks, 0..1.
	inline const FName CloudCover(TEXT("CloudCover"));
	inline const FName Wetness(TEXT("Wetness"));

	// The wind (FWindState, WindRules). Wind: xy the direction it blows towards, z speed, w the steady
	// lean as a share of height. WindDrift: xy how far the clouds have drifted (wind-speed seconds), zw
	// how far the gusts have travelled (cm, wrapped).
	inline const FName Wind(TEXT("Wind"));
	inline const FName WindDrift(TEXT("WindDrift"));
	inline const FName Snow(TEXT("Snow"));

	// x how hard it rains on screen (0..1), y the streaks' screen slant, z how thick the snow falls (0..1),
	// w a lightning flash (1 at the
	// strike, fading in a few frames).
	inline const FName Rain(TEXT("Rain"));
}

// Names in MPC_World: what the plants and the ground read (M_ToonProp's sway, M_PP_Toon's splashes,
// puddles and snow cover).
namespace WorldParameters
{
	// WindSway: x rocking phase, y rocking share of the lean, z flutter share of height, w flutter
	// phase. WindGust: x gust lean share, y gust size (cm), z rocking wavelength (cm).
	inline const FName WindSway(TEXT("WindSway"));
	inline const FName WindGust(TEXT("WindGust"));

	// One pair per puff slot (WindRules::MaxPuffs). WindPuffN: xy centre, z radius, w lean (0: unused).
	// WindPuffDirN: xy push direction, z outward share, w swirl share.
	inline const FName WindPuff[] = { TEXT("WindPuff0"), TEXT("WindPuff1"), TEXT("WindPuff2"), TEXT("WindPuff3") };
	inline const FName WindPuffDir[] = { TEXT("WindPuffDir0"), TEXT("WindPuffDir1"), TEXT("WindPuffDir2"), TEXT("WindPuffDir3") };
	static_assert(UE_ARRAY_COUNT(WindPuff) == WindRules::MaxPuffs && UE_ARRAY_COUNT(WindPuffDir) == WindRules::MaxPuffs);

	// Where the ground is: x the tile grid's origin height, y the height of one level (FTileGridLayout).
	// Flat tile tops lie on Origin.Z + L * LevelHeight, so the toon post process keeps rain splashes
	// to those planes and off beds, crates and canopies. Zero without tiles: splashes go anywhere.
	inline const FName Ground(TEXT("Ground"));

	// The tile grid's footprint: xy the outer corner of tile (0, 0), z the tile size (FTileGridLayout).
	// The tile material finds where in its tile a pixel is from it. Zero without tiles.
	inline const FName TileGrid(TEXT("TileGrid"));

	// x how full the puddles are, 0..1 (WeatherRules::GetPuddleLevel). Each tile shows its own capacity
	// times this (TilePuddles).
	inline const FName Puddles(TEXT("Puddles"));

	// x how much snow has built up, 0..1 (SnowRules::GetCover).
	inline const FName Snow(TEXT("Snow"));

	// SnowTrailWindow: xy the centre in cm, z the inverse size, w whether the trail is active.
	inline const FName SnowTrailWindow(TEXT("SnowTrailWindow"));

	// What the season makes of the green (SeasonColors): rgb a colour of luminance 1, w how much of it shows.
	inline const FName SeasonGrass(TEXT("SeasonGrass"));
	inline const FName SeasonLeaves(TEXT("SeasonLeaves"));

	inline const TCHAR* CollectionPath = TEXT("/Game/ChillFarmGame/Rendering/MPC_World.MPC_World");
}


// The vector parameters of M_SkyLights, the northern lights and the rainbow.
namespace SkyLightParameters
{
	// x strength 0..1, y seconds.
	inline const FName Aurora(TEXT("Aurora"));
	// xyz towards the sun, w strength 0..1.
	inline const FName Rainbow(TEXT("Rainbow"));

	inline const TCHAR* MaterialPath = TEXT("/Game/ChillFarmGame/Rendering/M_SkyLights.M_SkyLights");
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

	// In the editor it ticks only to keep the preview's clouds and plants moving.
	virtual bool ShouldTickIfViewportsOnly() const override;

	// The moment the sky shows now: the day cycle's in play, the preview's otherwise.
	FSkyTime GetSkyTime() const;

public:
	// The northern lights and the rainbow as shown now, for CFG.Mood.Report.
	FString DescribeLights() const;

public:
	// Empty uses the built-in palette (the class default object).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky")
	TObjectPtr<USkyLookData> Look;

	// MPC_Sky. Empty only skips the materials; the lights still follow the day.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky")
	TObjectPtr<UMaterialParameterCollection> Parameters;

	// MPC_World (WorldParameters): the sway, the puffs and the ground, kept out of MPC_Sky.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky")
	TSoftObjectPtr<UMaterialParameterCollection> WorldParameters;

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

	// A second dome just inside the first, for the northern lights and the rainbow, in play. A material of its own
	// (-run=MoodSetup), so M_SkyDome stays as it is. Hidden while there is nothing to show.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sky")
	TObjectPtr<UStaticMeshComponent> Lights;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky")
	TSoftObjectPtr<UMaterialInterface> LightsMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(SkyLightParameters::MaterialPath));

	// The painted wind lines around the farmer, in play.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sky")
	TObjectPtr<UWindGustComponent> Gusts;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sky")
	TObjectPtr<USnowTrailComponent> SnowTrail;

	// Fog, fireflies, leaves, butterflies and chimney smoke, in play.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sky")
	TObjectPtr<USkyMoodComponent> Mood;

	// Must stay beyond everything drawn, the haze end included (M_PP_Toon HazeEnd, 16,000).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sky", meta = (ClampMin = "20000"))
	float DomeRadius = 400000.f;

	// In play the weather (UWeatherSubsystem) decides the clouds and the wind (UWindSubsystem) through
	// the look's WeatherLooks. Without it (the editor) the sky shows this weather and wind direction.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Preview")
	EWeatherType PreviewWeather = EWeatherType::Clear;

	// How cloudy a clear preview day is (FDayWeather::Cloudiness). 0 is a sunny day without clouds.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Preview", meta = (ClampMin = "0", ClampMax = "2"))
	float PreviewCloudiness = 1.f;

	// World yaw the wind blows towards in the preview, in degrees.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Preview")
	float PreviewWindYaw = 30.f;

	// How windy the preview day is for its weather (FDayWeather::WindStrength).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Preview", meta = (ClampMin = "0", ClampMax = "2"))
	float PreviewWindStrength = 0.7f;

	// How wet the ground looks in the preview, 0..1.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Preview", meta = (ClampMin = "0", ClampMax = "1"))
	float PreviewWetness = 0.f;

	// How full the puddles are in the preview, 0..1.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Preview", meta = (ClampMin = "0", ClampMax = "1"))
	float PreviewPuddles = 0.f;

	// Played a moment after each lightning strike, if set. Soft: loaded in the background at BeginPlay.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weather")
	TSoftObjectPtr<USoundBase> ThunderSound;

	TSharedPtr<FStreamableHandle> ThunderSoundHandle;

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

	// This world's values of MPC_Sky and MPC_World. Null when the collection is not set.
	UMaterialParameterCollectionInstance* GetSkyInstance() const;
	UMaterialParameterCollectionInstance* GetWorldInstance() const;

private:
	// The weather the sky shows this frame.
	struct FSkyWeather
	{
		FWeatherNow Now;
		float Wetness = 0.f;
		float Puddles = 0.f;
		float SnowCover = 0.f;
	};

	const USkyLookData& GetLook() const;
	FSkyWeather GetSkyWeather(float InClockHour) const;
	FSkyMood GetMood(const FSkyTime& InTime, const FSkyWeather& InWeather) const;
	void FindLevelActors();
	void Apply(float InDeltaSeconds);
	void ApplyLights(const FSkyTime& InTime, const FSkyLookSample& InLook);
	void ApplyParameters(const FSkyTime& InTime, const FSkyLookSample& InLook, const FSkyWeather& InWeather, const FWeatherLook& InWeatherLook) const;
	void ApplyWindParameters() const;
	void ApplyGroundParameters(const FSkyTime& InTime, const FSkyWeather& InWeather, float InDeltaSeconds) const;
	void UpdateLightning(float InDeltaSeconds, float InStrikesPerMinute);
	float GetRainSlant(const FWindState& InWind) const;

	// The wind the sky shows: the wind subsystem's in play, the preview's otherwise.
	const FWindState& GetWind() const;
	void AdvancePreviewWind(float InDeltaSeconds);
	void UpdateDome();
	void ShowLights(const FSkyTime& InTime, const FSkyMood& InMood, float InDeltaSeconds);

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> LightsInstance;

	// As shown now, eased towards the mood's: the rules change from one hour to the next.
	float ShownAurora = 0.f;
	float ShownRainbow = 0.f;
	float LightsSeconds = 0.f;
	int32 LightsDay = 0;

	// Lightning: the flash now (1 at a strike), seconds to the next strike, seconds to the pending
	// thunder (negative when none).
	float Flash = 0.f;
	float NextStrikeSeconds = 0.f;
	float ThunderSeconds = -1.f;

	// The editor's wind, eased towards PreviewWindYaw and PreviewWeather's wind speed.
	FWindState PreviewWind;
};
