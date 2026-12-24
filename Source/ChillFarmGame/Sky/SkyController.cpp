#include "SkyController.h"

#include "DayCycleSubsystem.h"
#include "FarmCalendar.h"
#include "SeasonColors.h"
#include "SkyLookData.h"
#include "SkyMoodComponent.h"
#include "SnowRules.h"
#include "SnowTrailComponent.h"
#include "ThunderDelay.h"
#include "TileWorldSubsystem.h"
#include "WeatherSubsystem.h"
#include "WindGustComponent.h"
#include "WindSettings.h"
#include "WindSubsystem.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "UObject/ConstructorHelpers.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/SkyLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "MaterialShared.h"
#include "SceneInterface.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"


DEFINE_LOG_CATEGORY_STATIC(LogCFGSky, Log, All);

namespace SkyControllerPrivate
{
	TAutoConsoleVariable<float> CVarSnowForce(
		TEXT("CFG.Snow.Force"),
		-1.f,
		TEXT("Debug: override snow cover. -1 follows the weather, 0..1 sets the amount."));

	TAutoConsoleVariable<int32> CVarMoodForce(
		TEXT("CFG.Mood.Force"),
		0,
		TEXT("Debug: 1 shows all of the fog, dew, fireflies, leaves, butterflies, northern lights and rainbow at once, whatever the season and hour."));

	// How far away lightning strikes, in metres: the thunder follows after 0.8 to 3 seconds.
	constexpr float NearestStrike = 275.f;
	constexpr float FarthestStrike = 1030.f;

	// The lights' dome is this much smaller, so the sky never covers it.
	constexpr double LightsScale = 0.98;

	// Seconds the northern lights and the rainbow take to come or go.
	constexpr float LightsFadeSeconds = 20.f;

	// Full fog turns the haze and the horizon this far to grey.
	constexpr float FogPaleness = 0.6f;

	FAutoConsoleCommandWithWorld ReportCommand(
		TEXT("CFG.Sky.Report"),
		TEXT("Logs every MPC_Sky and MPC_World value as the materials see it now, flagging any that are not finite, and the sky dome's state."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* InWorld)
		{
			const ASkyController* Sky = nullptr;
			for (TActorIterator<ASkyController> It(InWorld); It; ++It) { Sky = *It; break; }
			if (!Sky)
			{
				UE_LOG(LogCFGSky, Warning, TEXT("No sky controller in this world."));
				return;
			}
			for (const auto* Instance : { Sky->GetSkyInstance(), Sky->GetWorldInstance() })
			{
				const auto* Collection = Instance ? Instance->GetCollection() : nullptr;
				if (!Collection) continue;
				UE_LOG(LogCFGSky, Log, TEXT("%s:"), *Collection->GetName());
				for (const auto& Parameter :Collection->VectorParameters)
				{
					FLinearColor Value;
					Instance->GetVectorParameterValue(Parameter.ParameterName, Value);
					const auto bFinite = FMath::IsFinite(Value.R) && FMath::IsFinite(Value.G) && FMath::IsFinite(Value.B) && FMath::IsFinite(Value.A);
					UE_LOG(LogCFGSky, Log, TEXT("  %-14s (%g, %g, %g, %g)%s"), *Parameter.ParameterName.ToString(), Value.R, Value.G, Value.B, Value.A, bFinite ? TEXT("") : TEXT("  <-- NOT FINITE"));
				}
				for (const auto& Parameter :Collection->ScalarParameters)
				{
					auto Value = 0.f;
					Instance->GetScalarParameterValue(Parameter.ParameterName, Value);
					UE_LOG(LogCFGSky, Log, TEXT("  %-14s %g%s"), *Parameter.ParameterName.ToString(), Value, FMath::IsFinite(Value) ? TEXT("") : TEXT("  <-- NOT FINITE"));
				}
			}
			const UStaticMeshComponent* Dome = Sky->Dome;
			UE_LOG(LogCFGSky, Log, TEXT("  dome: visible %d, at %s, scale %s, material %s"), Dome && Dome->IsVisible(), Dome ? *Dome->GetComponentLocation().ToString() : TEXT("-"),
				Dome ? *Dome->GetComponentScale().ToString() : TEXT("-"), Dome && Dome->GetMaterial(0) ? *Dome->GetMaterial(0)->GetPathName() : TEXT("none"));
			const auto* Material = Dome ? Dome->GetMaterial(0) : nullptr;
			if (!Material) return;

			const auto* Resource = InWorld->Scene ? Material->GetMaterialResource(InWorld->Scene->GetShaderPlatform()) : nullptr;
			// Compile errors and the shader map's collection ids only exist in editor builds; a cooked game
			// has precompiled shaders and reports -1 errors.
#if WITH_EDITOR
			const int32 NumCompileErrors = Resource ? Resource->GetCompileErrors().Num() : -1;
#else
			const int32 NumCompileErrors = -1;
#endif
			UE_LOG(LogCFGSky, Log, TEXT("  dome material: complete %d, resource %d, is sky %d, two sided %d, shader map %d, errors %d"),
				Material->IsComplete(), Resource != nullptr, Resource && Resource->IsSky(), Resource && Resource->IsTwoSided(),
				Resource && Resource->GetGameThreadShaderMap() != nullptr, NumCompileErrors);
#if WITH_EDITOR
			if (Resource)
			{
				for (const auto& Error : Resource->GetCompileErrors())
				{
					UE_LOG(LogCFGSky, Warning, TEXT("    %s"), *Error);
				}
				if (const auto* Map = Resource->GetGameThreadShaderMap())
				{
					for (const auto& Id : Map->GetShaderMapId().ReferencedParameterCollections)
					{
						UE_LOG(LogCFGSky, Log, TEXT("    shader map reads collection %s"),
							*Id.ToString());
					}
				}
			}
#endif
			for (const auto* Instance : { Sky->GetSkyInstance(), Sky->GetWorldInstance() })
			{
				if (Instance && Instance->GetCollection())
				{
					UE_LOG(LogCFGSky, Log, TEXT("    %s state %s"),
						*Instance->GetCollection()->GetName(), *Instance->GetCollection()->StateId.ToString());
				}
			}
		}));

	// Below this a light is switched off instead of drawn dark, so the light that is not up costs no
	// shadow pass.
	constexpr float MinLightIntensity = 0.001f;

	// Index 0 is the sun; the moon is the atmosphere's second light so the night sky scatters it.
	constexpr int32 MoonAtmosphereIndex = 1;

	// Through twilight both lights are on and only one can light translucency and fog: the sun wins.
	constexpr int32 SunForwardShadingPriority = 1;
	constexpr int32 MoonForwardShadingPriority = 0;

	// Lightning: extra sun at the strike and how fast the flash fades (it is gone within a few frames).
	constexpr float FlashSunLux = 20.f;
	constexpr float FlashFadePerSecond = 18.f;

	// Screen slant of the rain streaks per unit of cross wind.
	constexpr float RainSlantPerWind = 0.12f;

	void SetLight(UDirectionalLightComponent& InLight, const FVector& InTowardsLight, const FLinearColor& InColor, float InIntensity)
	{
		const auto bOn = InIntensity > MinLightIntensity;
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

	auto* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	Moon = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Moon"));
	Moon->SetupAttachment(Root);
	Moon->SetMobility(EComponentMobility::Movable);
	Moon->bAtmosphereSunLight = true;
	Moon->AtmosphereSunLightIndex = SkyControllerPrivate::MoonAtmosphereIndex;
	Moon->ForwardShadingPriority = SkyControllerPrivate::MoonForwardShadingPriority;
	// The toon bands draw no highlights, and one on the ground would darken a lamp's warm pool.
	Moon->SetSpecularScale(0.f);
	Moon->SetIntensity(0.f);

	Dome = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Dome"));
	Dome->SetupAttachment(Root);
	Dome->SetMobility(EComponentMobility::Movable);
	Dome->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Dome->SetCastShadow(false);
	Dome->bAffectDistanceFieldLighting = false;
	Dome->SetGenerateOverlapEvents(false);
	// The engine's sky sphere, copied so its own material is M_SkyDome: the engine's SM_SkySphere brings its
	// default sky material and ~16 MB of textures the dome never shows (D41).
	static ConstructorHelpers::FObjectFinder<UStaticMesh> DomeMesh(TEXT("/Game/ChillFarmGame/Rendering/SM_SkyDome.SM_SkyDome"));
	if (DomeMesh.Succeeded()) Dome->SetStaticMesh(DomeMesh.Object);

	Lights = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Lights"));
	Lights->SetupAttachment(Dome);
	Lights->SetRelativeScale3D(FVector(SkyControllerPrivate::LightsScale));
	Lights->SetMobility(EComponentMobility::Movable);
	Lights->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Lights->SetCastShadow(false);
	Lights->bAffectDistanceFieldLighting = false;
	Lights->SetGenerateOverlapEvents(false);
	Lights->SetVisibility(false);
	if (DomeMesh.Succeeded()) Lights->SetStaticMesh(DomeMesh.Object);

	Gusts = CreateDefaultSubobject<UWindGustComponent>(TEXT("Gusts"));
	SnowTrail = CreateDefaultSubobject<USnowTrailComponent>(TEXT("SnowTrail"));
	Mood = CreateDefaultSubobject<USkyMoodComponent>(TEXT("Mood"));

	Exposure = CreateDefaultSubobject<UPostProcessComponent>(TEXT("Exposure"));
	Exposure->SetupAttachment(Root);
	Exposure->bUnbound = true;
	auto& Settings = Exposure->Settings;
	Settings.bOverride_AutoExposureMethod = true;
	Settings.AutoExposureMethod = AEM_Manual;
	Settings.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	Settings.AutoExposureApplyPhysicalCameraExposure = false;
	Settings.bOverride_AutoExposureBias = true;
	Settings.AutoExposureBias = 0.f;
	Settings.bOverride_LensFlareIntensity = true;
	Settings.LensFlareIntensity = 0.f;

	WorldParameters = TSoftObjectPtr<UMaterialParameterCollection>(FSoftObjectPath(WorldParameters::CollectionPath));
}

UMaterialParameterCollectionInstance* ASkyController::GetSkyInstance() const
{
	auto* World = GetWorld();
	return World && Parameters ? World->GetParameterCollectionInstance(Parameters) : nullptr;
}

UMaterialParameterCollectionInstance* ASkyController::GetWorldInstance() const
{
	auto* World = GetWorld();
	auto* Collection = World ? WorldParameters.LoadSynchronous() : nullptr;
	return Collection ? World->GetParameterCollectionInstance(Collection) : nullptr;
}

void ASkyController::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	const auto* World = GetWorld();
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
	if (auto* Wind = GetWorld()->GetSubsystem<UWindSubsystem>()) Wind->SetLook(&GetLook());
	FindLevelActors();
	if (auto* Material = LightsMaterial.LoadSynchronous())
	{
		LightsInstance = UMaterialInstanceDynamic::Create(Material, this);
		Lights->SetMaterial(0, LightsInstance);
	}
	else UE_LOG(LogCFGSky, Warning, TEXT("No sky lights material (run -run=MoodSetup): no northern lights and no rainbow."));
	Apply(0.f);
	UpdateDome();
	if (!ThunderSound.IsNull()) ThunderSoundHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(ThunderSound.ToSoftObjectPath());
}

void ASkyController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// In the editor only the wind moves on: the lights stay where OnConstruction put them.
	const auto* World = GetWorld();
	if (World && !World->IsGameWorld())
	{
		AdvancePreviewWind(DeltaSeconds);
		ApplyWindParameters();
		return;
	}

	Apply(DeltaSeconds);
	UpdateDome();
}

bool ASkyController::ShouldTickIfViewportsOnly() const
{
	const auto* World = GetWorld();
	return bPreviewInEditor && World && !World->IsGameWorld();
}

const FWindState& ASkyController::GetWind() const
{
	const auto* World = GetWorld();
	const auto* Wind = World ? World->GetSubsystem<UWindSubsystem>() : nullptr;
	return Wind ? Wind->GetState() : PreviewWind;
}

void ASkyController::AdvancePreviewWind(float InDeltaSeconds)
{
	const auto Target = WindRules::MakeTarget(PreviewWindYaw, PreviewWindStrength, GetLook().GetWeatherLook(PreviewWeather));
	WindRules::Advance(PreviewWind, Target, GetDefault<UWindSettings>()->Tuning, InDeltaSeconds);
}

void ASkyController::UpdateDome()
{
	const UStaticMesh* Mesh = Dome->GetStaticMesh();
	const float MeshRadius = Mesh ? Mesh->GetBounds().SphereRadius : 0.f;
	if (MeshRadius > UE_KINDA_SMALL_NUMBER) Dome->SetWorldScale3D(FVector(DomeRadius / MeshRadius));

	// The dome must surround the camera wherever the farmer walks: a fixed dome would show its edge on a
	// big map. The editor has no player camera, so there it stays on this actor.
	const auto* World = GetWorld();
	const auto* Player = World && World->IsGameWorld() ? World->GetFirstPlayerController() : nullptr;
	if (!Player || !Player->PlayerCameraManager) return;
	Dome->SetWorldLocation(Player->PlayerCameraManager->GetCameraLocation());
}

FSkyTime ASkyController::GetSkyTime() const
{
	const auto* World = GetWorld();
	const auto* DayCycle = World ? World->GetSubsystem<UDayCycleSubsystem>() : nullptr;
	const auto& Path = GetLook().SunPath;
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
	auto* World = GetWorld();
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
	if (auto* SunLight = Sun ? Cast<UDirectionalLightComponent>(Sun->GetLightComponent()) : nullptr)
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
	if (Fog) return;

	for (TActorIterator<AExponentialHeightFog> It(World); It; ++It)
	{
		Fog = *It;
		break;
	}
}

ASkyController::FSkyWeather ASkyController::GetSkyWeather(float InClockHour) const
{
	FSkyWeather Weather;
	Weather.Now.From = Weather.Now.To = PreviewWeather;
	Weather.Now.Cloudiness = PreviewCloudiness;
	Weather.Wetness = PreviewWetness;
	Weather.Puddles = PreviewPuddles;

	const auto* World = GetWorld();
	const auto* WeatherSystem = World ? World->GetSubsystem<UWeatherSubsystem>() : nullptr;
	const auto HoursSinceDawn = InClockHour - FarmCalendar::DayStartHour;
	if (WeatherSystem && WeatherSystem->HasSeed())
	{
		Weather.Now = WeatherSystem->GetNow();
		Weather.Wetness = WeatherSystem->GetWetness();
		Weather.Puddles = WeatherSystem->GetPuddleLevel();
		Weather.SnowCover = SnowRules::GetCover(WeatherSystem->GetYesterday().Type, WeatherSystem->GetToday().Type,
			HoursSinceDawn);
	}
	else
	{
		Weather.SnowCover = SnowRules::GetCover(EWeatherType::Clear, PreviewWeather, HoursSinceDawn);
	}
	return Weather;
}

FSkyMood ASkyController::GetMood(const FSkyTime& InTime, const FSkyWeather& InWeather) const
{
	if (SkyControllerPrivate::CVarMoodForce.GetValueOnGameThread() != 0)
	{
		return { 1.f, 1.f, SkyMood::MaxFireflies, SkyMood::MaxLeaves, SkyMood::MaxButterflies, 1.f, 1.f };
	}

	FSkyMoodSources Sources;
	Sources.Season = InTime.Season;
	Sources.DayOfSeason = FarmCalendar::GetDayOfSeason(InTime.Day);
	Sources.ClockHour = InTime.ClockHour;
	Sources.Night = SkyMath::GetNightAmount(InTime);
	Sources.bRaining = InWeather.Now.bRaining;
	Sources.SnowCover = InWeather.SnowCover;
	const auto* WeatherSystem = GetWorld()->GetSubsystem<UWeatherSubsystem>();
	if (WeatherSystem && WeatherSystem->HasSeed())
	{
		Sources.bRainedYesterday = WeatherRules::IsWet(WeatherSystem->GetYesterday().Type);
		Sources.Temperature = WeatherSystem->GetTemperature();
		Sources.Yesterday = WeatherSystem->GetYesterday().Type;
		Sources.Today = WeatherSystem->GetToday().Type;
		Sources.bClearSky = InWeather.Now.To == EWeatherType::Clear && !InWeather.Now.bRaining;
	}
	return SkyMood::Get(Sources);
}

void ASkyController::Apply(float InDeltaSeconds)
{
	const auto* World = GetWorld();
	if (!World || !World->GetSubsystem<UWindSubsystem>()) AdvancePreviewWind(InDeltaSeconds);

	const auto Time = GetSkyTime();
	auto Weather = GetSkyWeather(Time.ClockHour);
	auto WeatherLook = GetLook().GetWeatherLook(Weather.Now);

	// The preview in the editor stays plain weather.
	if (World && World->IsGameWorld())
	{
		const auto MoodNow = GetMood(Time, Weather);
		Weather.Wetness = FMath::Max(Weather.Wetness, MoodNow.Dew * SkyMood::DewWetness);
		WeatherLook.FogPaleness = FMath::Max(WeatherLook.FogPaleness, MoodNow.Fog * SkyControllerPrivate::FogPaleness);
		Mood->Show(MoodNow, InDeltaSeconds);
		ShowLights(Time, MoodNow, InDeltaSeconds);
	}

	auto Sample = GetLook().Sample(Time);
	USkyLookData::ApplyWeather(Sample, WeatherLook);

	UpdateLightning(InDeltaSeconds, Weather.Now.bRaining ? WeatherLook.LightningPerMinute : 0.f);
	// A strike lights the land for a moment: more sun, and the toon material pushes everything into
	// its lit band (MPC_Sky Rain.w).
	Sample.SunIntensity += Flash * SkyControllerPrivate::FlashSunLux;

	ApplyLights(Time, Sample);
	ApplyParameters(Time, Sample, Weather, WeatherLook);
	ApplyGroundParameters(Time, Weather, InDeltaSeconds);
}

void ASkyController::ShowLights(const FSkyTime& InTime, const FSkyMood& InMood, float InDeltaSeconds)
{
	using namespace SkyControllerPrivate;

	if (!LightsInstance) return;
	LightsSeconds += InDeltaSeconds;
	ShownAurora = FMath::FInterpConstantTo(ShownAurora, InMood.Aurora, InDeltaSeconds, 1.f / LightsFadeSeconds);
	ShownRainbow = FMath::FInterpConstantTo(ShownRainbow, InMood.Rainbow, InDeltaSeconds, 1.f / LightsFadeSeconds);

	// After a night's sleep or a load there is nothing to fade from.
	if (LightsDay != InTime.Day)
	{
		LightsDay = InTime.Day;
		ShownAurora = InMood.Aurora;
		ShownRainbow = InMood.Rainbow;
	}

	const auto bShow = ShownAurora > 0.f || ShownRainbow > 0.f;
	if (Lights->IsVisible() != bShow) Lights->SetVisibility(bShow);
	if (!bShow) return;

	LightsInstance->SetVectorParameterValue(SkyLightParameters::Aurora, FLinearColor(ShownAurora, LightsSeconds, 0.f, 0.f));
	FLinearColor Rainbow(FVector3f(InTime.SunDirection));
	Rainbow.A = ShownRainbow;
	LightsInstance->SetVectorParameterValue(SkyLightParameters::Rainbow, Rainbow);
}

FString ASkyController::DescribeLights() const
{
	if (!LightsInstance) return TEXT("no material");
	return FString::Printf(TEXT("aurora %.2f, rainbow %.2f"), ShownAurora, ShownRainbow);
}

void ASkyController::UpdateLightning(float InDeltaSeconds, float InStrikesPerMinute)
{
	using namespace SkyControllerPrivate;

	constexpr float FlashCutoff = 0.01f;
	constexpr float SecondsPerMinute = 60.f;
	constexpr float MinStrikeGapMultiplier = 0.3f;
	constexpr float MaxStrikeGapMultiplier = 1.7f;

	Flash *= FMath::Exp(-FlashFadePerSecond * InDeltaSeconds);
	if (Flash < FlashCutoff) Flash = 0.f;

	if (ThunderSeconds >= 0.f)
	{
		ThunderSeconds -= InDeltaSeconds;
		if (ThunderSeconds < 0.f && !ThunderSound.IsNull()) UGameplayStatics::PlaySound2D(this, ThunderSound.LoadSynchronous());
	}

	if (InStrikesPerMinute <= 0.f || InDeltaSeconds <= 0.f)
	{
		NextStrikeSeconds = 0.f;
		return;
	}

	// Lightning is only for the eye and the ear, so plain random timing is fine here: unlike the
	// weather, it does not have to repeat after a load.
	const auto MeanGap = SecondsPerMinute / InStrikesPerMinute;
	if (NextStrikeSeconds <= 0.f)
	{
		NextStrikeSeconds = FMath::FRandRange(MinStrikeGapMultiplier, MaxStrikeGapMultiplier) * MeanGap;
	}
	NextStrikeSeconds -= InDeltaSeconds;
	if (!(NextStrikeSeconds <= 0.f)) return;

	Flash = 1.f;
	ThunderSeconds = ThunderDelay::Seconds(FMath::FRandRange(NearestStrike, FarthestStrike));
	NextStrikeSeconds = FMath::FRandRange(MinStrikeGapMultiplier, MaxStrikeGapMultiplier) * MeanGap;
}

float ASkyController::GetRainSlant(const FWindState& InWind) const
{
	// The streaks lean the way the wind blows across the screen: the wind's share along the camera's
	// right, times its strength. Without a player camera (the editor) the world X axis stands in.
	auto CameraRight = FVector::RightVector;
	const auto* World = GetWorld();
	const auto* Player = World && World->IsGameWorld() ? World->GetFirstPlayerController() : nullptr;
	if (Player && Player->PlayerCameraManager)
	{
		CameraRight = FRotationMatrix(Player->PlayerCameraManager->GetCameraRotation()).GetUnitAxis(EAxis::Y);
	}
	const FVector WindDirection(InWind.GetDirection(), 0.0);
	return static_cast<float>(FVector::DotProduct(WindDirection, CameraRight)) * InWind.Speed * SkyControllerPrivate::RainSlantPerWind;
}

void ASkyController::ApplyLights(const FSkyTime& InTime, const FSkyLookSample& InLook)
{
	if (auto* SunLight = Sun ? Cast<UDirectionalLightComponent>(Sun->GetLightComponent()) : nullptr)
	{
		SkyControllerPrivate::SetLight(*SunLight, InTime.SunDirection, InLook.SunColor, InLook.SunIntensity);
	}
	SkyControllerPrivate::SetLight(*Moon, InTime.MoonDirection, InLook.MoonColor, InLook.MoonIntensity);

	if (auto* Ambient = SkyLight ? SkyLight->GetLightComponent() : nullptr)
	{
		Ambient->SetLightColor(InLook.SkyLightColor);
		Ambient->SetIntensity(InLook.SkyLightIntensity);
	}

	if (auto* HeightFog = Fog ? Fog->GetComponent() : nullptr)
	{
		HeightFog->SetFogInscatteringColor(InLook.HazeColor);
		HeightFog->SetFogDensity(InLook.FogDensity);

		// The dome draws the sky's own haze: fogged as well, its colours would wash out to the fog colour.
		// Everything nearer keeps its fog (the toon material replaces it on the ground anyway).
		constexpr float FogCutoffDomeRadiusShare = 0.5f;
		const float Cutoff = FogCutoffDomeRadiusShare * DomeRadius;
		if (!FMath::IsNearlyEqual(HeightFog->FogCutoffDistance, Cutoff)) HeightFog->SetFogCutoffDistance(Cutoff);
	}

	Exposure->Settings.AutoExposureBias = InLook.ExposureBias + ExposureOffset;
}

void ASkyController::ApplyParameters(const FSkyTime& InTime, const FSkyLookSample& InLook, const FSkyWeather& InWeather, const FWeatherLook& InWeatherLook) const
{
	auto* World = GetWorld();
	auto* Instance = World && Parameters ? World->GetParameterCollectionInstance(Parameters) : nullptr;
	if (!Instance) return;

	const auto Light = SkyMath::GetKeyLightDirection(InTime);
	Instance->SetVectorParameterValue(SkyParameters::SunDirection, FLinearColor(InTime.SunDirection.X, InTime.SunDirection.Y, InTime.SunDirection.Z, InTime.SunElevation));
	Instance->SetVectorParameterValue(SkyParameters::MoonDirection, FLinearColor(InTime.MoonDirection.X, InTime.MoonDirection.Y, InTime.MoonDirection.Z, InTime.MoonIllumination));
	Instance->SetVectorParameterValue(SkyParameters::LightDirection, FLinearColor(Light.X, Light.Y, Light.Z, 0.f));

	auto SunColor = InLook.SunColor;
	SunColor.A = InLook.SunIntensity;
	Instance->SetVectorParameterValue(SkyParameters::SunColor, SunColor);
	Instance->SetVectorParameterValue(SkyParameters::ZenithColor, InLook.ZenithColor);
	Instance->SetVectorParameterValue(SkyParameters::HorizonColor, InLook.HorizonColor);
	Instance->SetVectorParameterValue(SkyParameters::HazeColor, InLook.HazeColor);
	Instance->SetVectorParameterValue(SkyParameters::ShadowTint, InLook.ShadowTint);

	auto LitTint = InLook.LitTint;
	LitTint.A = (InLook.SunIntensity + InLook.MoonIntensity) / SkyParameters::ReferenceLux;
	Instance->SetVectorParameterValue(SkyParameters::LitTint, LitTint);
	Instance->SetVectorParameterValue(SkyParameters::Time, FLinearColor(InTime.SolarHour, InTime.ClockHour, InTime.YearFraction, InTime.MoonPhase));
	Instance->SetScalarParameterValue(SkyParameters::Night, SkyMath::GetNightAmount(InTime));

	Instance->SetScalarParameterValue(SkyParameters::CloudCover, InWeatherLook.CloudCover);
	Instance->SetScalarParameterValue(SkyParameters::Wetness, InWeather.Wetness);
	Instance->SetVectorParameterValue(SkyParameters::Rain, FLinearColor(InWeatherLook.RainAmount, GetRainSlant(GetWind()), InWeatherLook.SnowAmount, Flash));
	ApplyWindParameters();
}

void ASkyController::ApplyGroundParameters(const FSkyTime& InTime, const FSkyWeather& InWeather, float InDeltaSeconds) const
{
	auto* Instance = GetWorldInstance();
	if (!Instance) return;

	const auto* Tiles = GetWorld()->GetSubsystem<UTileWorldSubsystem>();
	auto Ground = FLinearColor::Transparent;
	auto Grid = FLinearColor::Transparent;
	if (Tiles && Tiles->HasTiles())
	{
		const auto& Layout = Tiles->GetLayout();
		Ground = FLinearColor(static_cast<float>(Layout.Origin.Z), Layout.LevelHeight, 0.f, 0.f);
		Grid = FLinearColor(static_cast<float>(Layout.Origin.X), static_cast<float>(Layout.Origin.Y), Layout.TileSize, 0.f);
	}
	Instance->SetVectorParameterValue(WorldParameters::Ground, Ground);
	Instance->SetVectorParameterValue(WorldParameters::TileGrid, Grid);
	Instance->SetVectorParameterValue(WorldParameters::Puddles, FLinearColor(InWeather.Puddles, 0.f, 0.f, 0.f));

	const auto ForcedSnow = SkyControllerPrivate::CVarSnowForce.GetValueOnGameThread();
	const auto SnowCover = ForcedSnow >= 0.f ? FMath::Min(ForcedSnow, 1.f) : InWeather.SnowCover;
	Instance->SetVectorParameterValue(WorldParameters::Snow, FLinearColor(SnowCover, 0.f, 0.f, 0.f));

	const auto Season = SeasonColors::GetForDay(InTime.Day);
	Instance->SetVectorParameterValue(WorldParameters::SeasonGrass, Season.Grass);
	Instance->SetVectorParameterValue(WorldParameters::SeasonLeaves, Season.Leaves);

	const auto Window = GetWorld()->IsGameWorld()
		? SnowTrail->UpdateTrail(InDeltaSeconds, SnowCover, InWeather.Now.To == EWeatherType::Snow)
		: FLinearColor::Transparent;
	Instance->SetVectorParameterValue(WorldParameters::SnowTrailWindow, Window);
}

void ASkyController::ApplyWindParameters() const
{
	auto* SkyInstance = GetSkyInstance();
	auto* WorldInstance = GetWorldInstance();
	if (!SkyInstance && !WorldInstance) return;

	const auto& Wind = GetWind();
	const auto& Tuning = GetDefault<UWindSettings>()->Tuning;
	const auto Direction = Wind.GetDirection();
	const auto Color = [](double InX, double InY, double InZ, double InW)
	{
		return FLinearColor(static_cast<float>(InX), static_cast<float>(InY), static_cast<float>(InZ), static_cast<float>(InW));
	};

	if (SkyInstance)
	{
		SkyInstance->SetVectorParameterValue(SkyParameters::Wind, Color(Direction.X, Direction.Y, Wind.Speed, Wind.Lean));
		SkyInstance->SetVectorParameterValue(SkyParameters::WindDrift, Color(Wind.CloudOffset.X, Wind.CloudOffset.Y, Wind.GustOffset.X, Wind.GustOffset.Y));
	}
	if (!WorldInstance) return;
	WorldInstance->SetVectorParameterValue(WorldParameters::WindSway, Color(Wind.SwayPhase, Tuning.SwayShare, Tuning.FlutterAmount, Wind.FlutterPhase));
	WorldInstance->SetVectorParameterValue(WorldParameters::WindGust, Color(Tuning.GustLean, Tuning.GustSize, Tuning.SwayWavelength, 0.0));

	// Unused slots get lean 0, which the material skips.
	const auto Puffs = WindRules::GetActivePuffs(Wind);
	for (int32 Slot = 0; Slot < WindRules::MaxPuffs; ++Slot)
	{
		const auto Puff = Puffs.IsValidIndex(Slot) ? Puffs[Slot] : FWindPuff();
		WorldInstance->SetVectorParameterValue(WorldParameters::WindPuff[Slot], Color(Puff.Center.X, Puff.Center.Y, Puff.Radius, Puff.Lean));
		WorldInstance->SetVectorParameterValue(WorldParameters::WindPuffDir[Slot], Color(Puff.Direction.X, Puff.Direction.Y, Puff.Outward, Puff.Swirl));
	}
}
