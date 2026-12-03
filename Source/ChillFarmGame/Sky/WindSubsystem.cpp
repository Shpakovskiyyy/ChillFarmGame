#include "WindSubsystem.h"

#include "SkyLookData.h"
#include "WeatherSubsystem.h"
#include "WindSettings.h"

#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogCFGWind, Log, All);


namespace WindSubsystemPrivate
{
	// Before the weather has a seed the sky shows yaw 30 at speed 1, as it did before the weather (D26).
	constexpr float FallbackYaw = 30.f;

	TAutoConsoleVariable<bool> CVarDebug(
		TEXT("CFG.Wind.Debug"),
		false,
		TEXT("Draws the wind around the player: an arrow per point for the lean (red inside a gust), circles for the puffs."));

	// The debug grid: points this far apart, this many to each side of the player, arrows this long
	// per unit of lean.
	constexpr float DebugSpacing = 200.f;
	constexpr int32 DebugHalfCount = 6;
	constexpr float DebugArrowPerLean = 1500.f;

	FAutoConsoleCommandWithWorld ReportCommand(
		TEXT("CFG.Wind.Report"),
		TEXT("Logs the wind now: direction, speed, lean, the gust at the player and the active puffs."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* InWorld)
		{
			const UWindSubsystem* Wind = InWorld ? InWorld->GetSubsystem<UWindSubsystem>() : nullptr;
			if (!Wind)
			{
				UE_LOG(LogCFGWind, Warning, TEXT("No wind in this world (it only blows while playing)."));
				return;
			}

			const FWindState& State = Wind->GetState();
			const FWindTarget Target = Wind->GetTarget();
			const APlayerController* Player = InWorld->GetFirstPlayerController();
			const APawn* Pawn = Player ? Player->GetPawn() : nullptr;
			const FVector2D Where = Pawn ? FVector2D(Pawn->GetActorLocation()) : FVector2D::ZeroVector;

			UE_LOG(LogCFGWind, Log, TEXT("Wind: towards %.0f deg (day %.0f), speed %.2f (day's target %.2f, lull %.2f), lean %.3f of height (max %.3f)"),
				State.Yaw, Target.Yaw, State.Speed, Target.Speed, WindRules::GetLull(State.Seconds, Wind->GetTuning()), State.Lean, Wind->GetTuning().MaxLean);
			UE_LOG(LogCFGWind, Log, TEXT("  at the player: gust %.2f, lean %.3f; %d puff(s) active"),
				WindRules::GetGust(State, Wind->GetTuning(), Where), Wind->SampleAt(FVector(Where, 0.0)).Size(), WindRules::GetActivePuffs(State).Num());
		}));
}


bool UWindSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	// Like the weather it follows, the wind only blows while playing; the editor previews it through
	// the sky controller.
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UWindSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Weather = Collection.InitializeDependency<UWeatherSubsystem>();
}

TStatId UWindSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UWindSubsystem, STATGROUP_Tickables);
}

void UWindSubsystem::SetLook(const USkyLookData* InLook)
{
	Look = InLook;
}

const FWindTuning& UWindSubsystem::GetTuning() const
{
	return GetDefault<UWindSettings>()->Tuning;
}

FWindTarget UWindSubsystem::GetTarget() const
{
	const USkyLookData* SkyLook = Look.Get();
	const USkyLookData& LookData = SkyLook ? *SkyLook : *GetDefault<USkyLookData>();

	const UWeatherSubsystem* WeatherSystem = Weather.Get();
	if (!WeatherSystem || !WeatherSystem->HasSeed())
	{
		return WindRules::MakeTarget(WindSubsystemPrivate::FallbackYaw, 1.f, FWeatherLook());
	}
	const FDayWeather Today = WeatherSystem->GetToday();
	return WindRules::MakeTarget(Today.WindYaw, Today.WindStrength, LookData.GetWeatherLook(WeatherSystem->GetNow()));
}

void UWindSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	const UWorld* World = GetWorld();
	if (!World || !World->HasBegunPlay()) return;

	UpdateStepPuff();
	Advance(DeltaTime);
	if (WindSubsystemPrivate::CVarDebug.GetValueOnGameThread()) DrawDebug();
}

void UWindSubsystem::Advance(float InDeltaSeconds)
{
	WindRules::Advance(State, GetTarget(), GetTuning(), InDeltaSeconds);
}

void UWindSubsystem::UpdateStepPuff()
{
	const UWorld* World = GetWorld();
	const APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
	const APawn* Pawn = Player ? Player->GetPawn() : nullptr;
	State.StepPuff = Pawn
		? WindRules::MakeStepPuff(FVector2D(Pawn->GetActorLocation()), FVector2D(Pawn->GetVelocity()), GetTuning())
		: FWindPuff();
}

FVector2D UWindSubsystem::SampleAt(const FVector& InLocation) const
{
	return WindRules::Sample(State, GetTuning(), FVector2D(InLocation));
}

void UWindSubsystem::AddToolPuff(const FVector& InLocation)
{
	AddPuff(WindRules::MakeToolPuff(FVector2D(InLocation), GetTuning()));
}

void UWindSubsystem::AddPuff(const FWindPuff& InPuff)
{
	WindRules::AddPuff(State, InPuff);
}

void UWindSubsystem::DrawDebug() const
{
	using namespace WindSubsystemPrivate;

	const UWorld* World = GetWorld();
	const APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
	const APawn* Pawn = Player ? Player->GetPawn() : nullptr;
	if (!Pawn) return;

	const FVector Center = Pawn->GetActorLocation();
	const FWindTuning& Tuning = GetTuning();
	for (int32 Y = -DebugHalfCount; Y <= DebugHalfCount; ++Y)
	{
		for (int32 X = -DebugHalfCount; X <= DebugHalfCount; ++X)
		{
			const FVector Start = Center + FVector(X * DebugSpacing, Y * DebugSpacing, 0.0);
			const FVector2D Lean = WindRules::Sample(State, Tuning, FVector2D(Start));
			const float Gust = WindRules::GetGust(State, Tuning, FVector2D(Start));
			const FColor Color = FLinearColor::LerpUsingHSV(FLinearColor(0.2f, 0.6f, 1.f), FLinearColor(1.f, 0.2f, 0.1f), Gust).ToFColor(true);
			DrawDebugDirectionalArrow(World, Start, Start + FVector(Lean * DebugArrowPerLean, 0.0), 30.f, Color, false, -1.f, 0, 2.f);
		}
	}
	for (const FWindPuff& Puff : WindRules::GetActivePuffs(State))
	{
		DrawDebugCircle(World, FVector(Puff.Center, Center.Z), Puff.Radius, 32, FColor::Yellow, false, -1.f, 0, 2.f, FVector::XAxisVector, FVector::YAxisVector, false);
	}
}
