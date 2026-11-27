#include "SkyController.h"

#include "DayCycleSubsystem.h"
#include "SkyLookData.h"
#include "WeatherSubsystem.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerController.h"
#include "UObject/ConstructorHelpers.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/SkyLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"


namespace SkyControllerPrivate
{
	// Below this a light is switched off instead of drawn dark, so the light that is not up costs no
	// shadow pass.
	constexpr float MinLightIntensity = 0.001f;

	// Index 0 is the sun; the moon is the atmosphere's second light so the night sky scatters it.
	constexpr int32 MoonAtmosphereIndex = 1;

	// Through twilight both lights are on and only one can light translucency and fog: the sun wins.
	constexpr int32 SunForwardShadingPriority = 1;
	constexpr int32 MoonForwardShadingPriority = 0;

	// Lightning: extra sun at the strike, how fast the flash fades (it is gone within a few frames),
	// and how long the thunder takes to arrive.
	constexpr float FlashSunLux = 20.f;
	constexpr float FlashFadePerSecond = 18.f;
	constexpr float ThunderDelayMin = 0.8f;
	constexpr float ThunderDelayMax = 3.f;

	// Screen slant of the rain streaks per unit of cross wind.
	constexpr float RainSlantPerWind = 0.12f;

	void SetLight(UDirectionalLightComponent& InLight, const FVector& InTowardsLight, const FLinearColor& InColor, float InIntensity)
	{
		const bool bOn = InIntensity > MinLightIntensity;
		InLight.SetVisibility(bOn);
		if (!bOn) return;

		InLight.SetWorldRotation((-InTowardsLight).Rotation());
		InLight.SetLightColor(InColor, false);
		InLight.SetIntensity(InIntensity);
	}
}


ASkyController::ASkyController()
{
	PrimaryActorTick.bCanEverTick = true;
	// After the camera has moved this frame, so the dome is centred on where it is drawn from.
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	Moon = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Moon"));
	Moon->SetupAttachment(Root);
	Moon->SetMobility(EComponentMobility::Movable);
	Moon->bAtmosphereSunLight = true;
	Moon->AtmosphereSunLightIndex = SkyControllerPrivate::MoonAtmosphereIndex;
	Moon->ForwardShadingPriority = SkyControllerPrivate::MoonForwardShadingPriority;
	Moon->SetIntensity(0.f);

	Dome = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Dome"));
	Dome->SetupAttachment(Root);
	Dome->SetMobility(EComponentMobility::Movable);
	Dome->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Dome->SetCastShadow(false);
	Dome->bAffectDistanceFieldLighting = false;
	Dome->SetGenerateOverlapEvents(false);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> DomeMesh(TEXT("/Engine/EngineSky/SM_SkySphere.SM_SkySphere"));
	if (DomeMesh.Succeeded()) Dome->SetStaticMesh(DomeMesh.Object);

	Exposure = CreateDefaultSubobject<UPostProcessComponent>(TEXT("Exposure"));
	Exposure->SetupAttachment(Root);
	Exposure->bUnbound = true;
	FPostProcessSettings& Settings = Exposure->Settings;
	Settings.bOverride_AutoExposureMethod = true;
	Settings.AutoExposureMethod = AEM_Manual;
	Settings.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	Settings.AutoExposureApplyPhysicalCameraExposure = false;
	Settings.bOverride_AutoExposureBias = true;
	Settings.AutoExposureBias = 0.f;
	Settings.bOverride_LensFlareIntensity = true;
	Settings.LensFlareIntensity = 0.f;
}

void ASkyController::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	const UWorld* World = GetWorld();
	if (bPreviewInEditor && World && !World->IsGameWorld())
	{
		FindLevelActors();
		Apply(0.f);
	}
	UpdateDome();
}

void ASkyController::BeginPlay()
{
	Super::BeginPlay();
	FindLevelActors();
	Apply(0.f);
	UpdateDome();
}

void ASkyController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Apply(DeltaSeconds);
	UpdateDome();
}

void ASkyController::UpdateDome()
{
	const UStaticMesh* Mesh = Dome->GetStaticMesh();
	const float MeshRadius = Mesh ? Mesh->GetBounds().SphereRadius : 0.f;
	if (MeshRadius > UE_KINDA_SMALL_NUMBER) Dome->SetWorldScale3D(FVector(DomeRadius / MeshRadius));

	// The dome must surround the camera wherever the farmer walks: a fixed dome would show its edge on a
	// big map. The editor has no player camera, so there it stays on this actor.
	const UWorld* World = GetWorld();
	const APlayerController* Player = World && World->IsGameWorld() ? World->GetFirstPlayerController() : nullptr;
	if (Player && Player->PlayerCameraManager)
	{
		Dome->SetWorldLocation(Player->PlayerCameraManager->GetCameraLocation());
	}
}

FSkyTime ASkyController::GetSkyTime() const
{
	const UWorld* World = GetWorld();
	const UDayCycleSubsystem* DayCycle = World ? World->GetSubsystem<UDayCycleSubsystem>() : nullptr;
	const FSkySunPath& Path = GetLook().SunPath;
	return DayCycle
		? SkyMath::Evaluate(Path, DayCycle->GetDay(), DayCycle->GetTimeOfDay01())
		: SkyMath::Evaluate(Path, PreviewDay, PreviewTimeOfDay01);
}

const USkyLookData& ASkyController::GetLook() const
{
	return Look ? *Look : *GetDefault<USkyLookData>();
}

void ASkyController::FindLevelActors()
{
	UWorld* World = GetWorld();
	if (!World) return;

	if (!Sun)
	{
		for (TActorIterator<ADirectionalLight> It(World); It; ++It)
		{
			Sun = *It;
			break;
		}
	}
	// A stationary light refuses to turn at runtime.
	if (UDirectionalLightComponent* SunLight = Sun ? Sun->GetComponent() : nullptr)
	{
		if (SunLight->Mobility != EComponentMobility::Movable) SunLight->SetMobility(EComponentMobility::Movable);
		if (SunLight->ForwardShadingPriority <= SkyControllerPrivate::MoonForwardShadingPriority)
		{
			SunLight->SetForwardShadingPriority(SkyControllerPrivate::SunForwardShadingPriority);
		}
	}
	if (!SkyLight)
	{
		for (TActorIterator<ASkyLight> It(World); It; ++It)
		{
			SkyLight = *It;
			break;
		}
	}
	if (!Fog)
	{
		for (TActorIterator<AExponentialHeightFog> It(World); It; ++It)
		{
			Fog = *It;
			break;
		}
	}
}

ASkyController::FSkyWeather ASkyController::GetSkyWeather() const
{
	FSkyWeather Weather;
	Weather.Now.From = Weather.Now.To = PreviewWeather;
	Weather.WindYaw = PreviewWindYaw;
	Weather.Wetness = PreviewWetness;

	const UWorld* World = GetWorld();
	const UWeatherSubsystem* WeatherSystem = World ? World->GetSubsystem<UWeatherSubsystem>() : nullptr;
	if (WeatherSystem && WeatherSystem->HasSeed())
	{
		Weather.Now = WeatherSystem->GetNow();
		Weather.WindYaw = WeatherSystem->GetToday().WindYaw;
		Weather.Wetness = WeatherSystem->GetWetness();
	}
	return Weather;
}

void ASkyController::Apply(float InDeltaSeconds)
{
	const FSkyTime Time = GetSkyTime();
	const FSkyWeather Weather = GetSkyWeather();
	const FWeatherLook WeatherLook = GetLook().GetWeatherLook(Weather.Now);

	FSkyLookSample Sample = GetLook().Sample(Time);
	USkyLookData::ApplyWeather(Sample, WeatherLook);

	UpdateLightning(InDeltaSeconds, Weather.Now.bRaining ? WeatherLook.LightningPerMinute : 0.f);
	// A strike lights the land for a moment: more sun, and the toon material pushes everything into
	// its lit band (MPC_Sky Rain.w).
	Sample.SunIntensity += Flash * SkyControllerPrivate::FlashSunLux;

	ApplyLights(Time, Sample);
	ApplyParameters(Time, Sample, Weather, WeatherLook);
}

void ASkyController::UpdateLightning(float InDeltaSeconds, float InStrikesPerMinute)
{
	using namespace SkyControllerPrivate;

	Flash *= FMath::Exp(-FlashFadePerSecond * InDeltaSeconds);
	if (Flash < 0.01f) Flash = 0.f;

	if (ThunderSeconds >= 0.f)
	{
		ThunderSeconds -= InDeltaSeconds;
		if (ThunderSeconds < 0.f && ThunderSound) UGameplayStatics::PlaySound2D(this, ThunderSound);
	}

	if (InStrikesPerMinute <= 0.f || InDeltaSeconds <= 0.f)
	{
		NextStrikeSeconds = 0.f;
		return;
	}

	// Lightning is only for the eye and the ear, so plain random timing is fine here: unlike the
	// weather, it does not have to repeat after a load.
	const float MeanGap = 60.f / InStrikesPerMinute;
	if (NextStrikeSeconds <= 0.f) NextStrikeSeconds = FMath::FRandRange(0.3f, 1.7f) * MeanGap;
	NextStrikeSeconds -= InDeltaSeconds;
	if (NextStrikeSeconds <= 0.f)
	{
		Flash = 1.f;
		ThunderSeconds = FMath::FRandRange(ThunderDelayMin, ThunderDelayMax);
		NextStrikeSeconds = FMath::FRandRange(0.3f, 1.7f) * MeanGap;
	}
}

float ASkyController::GetRainSlant(const FSkyWeather& InWeather, const FWeatherLook& InWeatherLook) const
{
	// The streaks lean the way the wind blows across the screen: the wind's share along the camera's
	// right, times its strength. Without a player camera (the editor) the world X axis stands in.
	FVector CameraRight = FVector::RightVector;
	const UWorld* World = GetWorld();
	const APlayerController* Player = World && World->IsGameWorld() ? World->GetFirstPlayerController() : nullptr;
	if (Player && Player->PlayerCameraManager)
	{
		CameraRight = FRotationMatrix(Player->PlayerCameraManager->GetCameraRotation()).GetUnitAxis(EAxis::Y);
	}
	const FVector WindDirection = FRotator(0.f, InWeather.WindYaw, 0.f).Vector();
	return static_cast<float>(FVector::DotProduct(WindDirection, CameraRight)) * InWeatherLook.WindSpeed * SkyControllerPrivate::RainSlantPerWind;
}

void ASkyController::ApplyLights(const FSkyTime& InTime, const FSkyLookSample& InLook)
{
	if (UDirectionalLightComponent* SunLight = Sun ? Sun->GetComponent() : nullptr)
	{
		SkyControllerPrivate::SetLight(*SunLight, InTime.SunDirection, InLook.SunColor, InLook.SunIntensity);
	}
	SkyControllerPrivate::SetLight(*Moon, InTime.MoonDirection, InLook.MoonColor, InLook.MoonIntensity);

	if (USkyLightComponent* Ambient = SkyLight ? SkyLight->GetLightComponent() : nullptr)
	{
		Ambient->SetLightColor(InLook.SkyLightColor);
		Ambient->SetIntensity(InLook.SkyLightIntensity);
	}

	if (UExponentialHeightFogComponent* HeightFog = Fog ? Fog->GetComponent() : nullptr)
	{
		HeightFog->SetFogInscatteringColor(InLook.HazeColor);
		HeightFog->SetFogDensity(InLook.FogDensity);

		// The dome draws the sky's own haze: fogged as well, its colours would wash out to the fog colour.
		// Everything nearer keeps its fog (the toon material replaces it on the ground anyway).
		const float Cutoff = 0.5f * DomeRadius;
		if (!FMath::IsNearlyEqual(HeightFog->FogCutoffDistance, Cutoff)) HeightFog->SetFogCutoffDistance(Cutoff);
	}

	Exposure->Settings.AutoExposureBias = InLook.ExposureBias + ExposureOffset;
}

void ASkyController::ApplyParameters(const FSkyTime& InTime, const FSkyLookSample& InLook, const FSkyWeather& InWeather, const FWeatherLook& InWeatherLook) const
{
	UWorld* World = GetWorld();
	UMaterialParameterCollectionInstance* Instance = World && Parameters ? World->GetParameterCollectionInstance(Parameters) : nullptr;
	if (!Instance) return;

	const FVector Light = SkyMath::GetKeyLightDirection(InTime);
	Instance->SetVectorParameterValue(SkyParameters::SunDirection, FLinearColor(InTime.SunDirection.X, InTime.SunDirection.Y, InTime.SunDirection.Z, InTime.SunElevation));
	Instance->SetVectorParameterValue(SkyParameters::MoonDirection, FLinearColor(InTime.MoonDirection.X, InTime.MoonDirection.Y, InTime.MoonDirection.Z, InTime.MoonIllumination));
	Instance->SetVectorParameterValue(SkyParameters::LightDirection, FLinearColor(Light.X, Light.Y, Light.Z, 0.f));

	FLinearColor SunColor = InLook.SunColor;
	SunColor.A = InLook.SunIntensity;
	Instance->SetVectorParameterValue(SkyParameters::SunColor, SunColor);
	Instance->SetVectorParameterValue(SkyParameters::ZenithColor, InLook.ZenithColor);
	Instance->SetVectorParameterValue(SkyParameters::HorizonColor, InLook.HorizonColor);
	Instance->SetVectorParameterValue(SkyParameters::HazeColor, InLook.HazeColor);
	Instance->SetVectorParameterValue(SkyParameters::ShadowTint, InLook.ShadowTint);

	FLinearColor LitTint = InLook.LitTint;
	LitTint.A = (InLook.SunIntensity + InLook.MoonIntensity) / SkyParameters::ReferenceLux;
	Instance->SetVectorParameterValue(SkyParameters::LitTint, LitTint);
	Instance->SetVectorParameterValue(SkyParameters::Time, FLinearColor(InTime.SolarHour, InTime.ClockHour, InTime.YearFraction, InTime.MoonPhase));
	Instance->SetScalarParameterValue(SkyParameters::Night, SkyMath::GetNightAmount(InTime));

	const FVector WindDirection = FRotator(0.f, InWeather.WindYaw, 0.f).Vector();
	Instance->SetScalarParameterValue(SkyParameters::CloudCover, InWeatherLook.CloudCover);
	Instance->SetVectorParameterValue(SkyParameters::Wind, FLinearColor(WindDirection.X, WindDirection.Y, InWeatherLook.WindSpeed, 0.f));
	Instance->SetScalarParameterValue(SkyParameters::Wetness, InWeather.Wetness);
	Instance->SetVectorParameterValue(SkyParameters::Rain, FLinearColor(InWeatherLook.RainAmount, GetRainSlant(InWeather, InWeatherLook), 0.f, Flash));
}
