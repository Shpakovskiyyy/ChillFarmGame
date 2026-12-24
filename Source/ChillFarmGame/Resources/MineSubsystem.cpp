#include "MineSubsystem.h"

#include "DayCycleSubsystem.h"
#include "MineRoom.h"
#include "OreHits.h"
#include "TileWorldSubsystem.h"
#include "WeatherSubsystem.h"

#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PawnMovementComponent.h"
#include "GameFramework/WorldSettings.h"

DEFINE_LOG_CATEGORY_STATIC(LogCFGMine, Log, All);


void UMineSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (auto* DayCycle = Collection.InitializeDependency<UDayCycleSubsystem>()) DayCycle->OnNight.AddUObject(this, &UMineSubsystem::HandleNight);
}

void UMineSubsystem::Deinitialize()
{
	if (auto* DayCycle = GetWorld() ? GetWorld()->GetSubsystem<UDayCycleSubsystem>() : nullptr) DayCycle->OnNight.RemoveAll(this);
	Super::Deinitialize();
}

int32 UMineSubsystem::GetToday() const
{
	const auto* DayCycle = GetWorld() ? GetWorld()->GetSubsystem<UDayCycleSubsystem>() : nullptr;
	return DayCycle ? DayCycle->GetDay() : 1;
}

int32 UMineSubsystem::GetSeed() const
{
	const auto* Weather = GetWorld() ? GetWorld()->GetSubsystem<UWeatherSubsystem>() : nullptr;
	return Weather && Weather->HasSeed() ? Weather->GetSeed() : 0;
}

void UMineSubsystem::EnsureToday()
{
	const auto Today = GetToday();
	if (Mine.Day == Today && Mine.Run.Rocks.Num() == MineFloor::NumRocks) return;
	Mine.Day = Today;
	MineFloor::MakeRun(GetSeed(), Today).Capture(Mine.Run);
}

const TArray<FMineSavedRock>& UMineSubsystem::GetRocks()
{
	EnsureToday();
	return Mine.Run.Rocks;
}

TArray<FIntPoint> UMineSubsystem::GetRockTiles()
{
	EnsureToday();
	return MineFloor::GetRockTiles(GetSeed(), Mine.Day);
}

bool UMineSubsystem::Strike(int32 InRock, int32 InPickaxeLevel)
{
	EnsureToday();
	FMineRun Run;
	Run.Apply(Mine.Run);
	// Only the hoe wears out (UFarmerComponent::GetHoeWear), so the pickaxe is as good as new for every hit.
	FToolWear Wear(1);
	const auto bBroke = Run.Strike(InRock, OreHits::MinStep + InPickaxeLevel, Wear);
	Run.Capture(Mine.Run);
	if (bBroke) OnChanged.Broadcast();
	return bBroke;
}

int32 UMineSubsystem::GetHitsLeft(int32 InRock, int32 InPickaxeLevel)
{
	const auto& Rocks = GetRocks();
	if (!Rocks.IsValidIndex(InRock) || Rocks[InRock].bBroken) return 0;
	return FMath::Max(1, OreHits::Hits(Rocks[InRock].Size, OreHits::MinStep + InPickaxeLevel) - Rocks[InRock].Hits);
}

bool UMineSubsystem::HasClay()
{
	EnsureToday();
	return Mine.Run.Clay == 0;
}

int32 UMineSubsystem::DigClay(int32 InHoeLevel)
{
	if (!HasClay()) return 0;
	FMineRun Run;
	Run.Apply(Mine.Run);
	// It is damp down here.
	const int32 Dug = Run.DigClay(InHoeLevel, true);
	Run.Capture(Mine.Run);
	OnChanged.Broadcast();
	return Dug;
}

FTransform UMineSubsystem::GetSurfaceTransform(const APawn& InPawn) const
{
	return bInside && Visitor == &InPawn ? SurfaceTransform : InPawn.GetActorTransform();
}

bool UMineSubsystem::Enter(APawn& InPawn, const FVector& InEntrance)
{
	const auto* TileWorld = GetWorld()->GetSubsystem<UTileWorldSubsystem>();
	if (bInside || !TileWorld || !TileWorld->HasTiles()) return false;

	// Deeper than the camera is ever above the farmer (about 3100), so the land stays out of its way.
	constexpr double Depth = 6000.0;
	const auto& Layout = TileWorld->GetLayout();
	const FVector Floor(InEntrance.X, InEntrance.Y, Layout.Origin.Z - Depth);

	// A level may end the world just below its ground.
	constexpr float KillMargin = 2000.f;
	auto* Settings = GetWorld()->GetWorldSettings();
	Settings->KillZ = FMath::Min(Settings->KillZ, static_cast<float>(Floor.Z) - KillMargin);

	EnsureToday();
	CloseRoom();
	Room = GetWorld()->SpawnActor<AMineRoom>(AMineRoom::StaticClass(), FTransform(Floor));
	if (!Room) return false;
	Room->Build(static_cast<double>(Layout.TileSize));

	constexpr double Clearance = 2.0;
	const auto From = InPawn.GetActorTransform();
	// Beside the ladder.
	const auto Arrival = Floor + FVector(0.0, static_cast<double>(Layout.TileSize), InPawn.GetDefaultHalfHeight() + Clearance);
	Halt(InPawn);
	if (!InPawn.TeleportTo(Arrival, InPawn.GetActorRotation(), false, true))
	{
		UE_LOG(LogCFGMine, Warning, TEXT("Could not go down to %s"), *Arrival.ToString());
		CloseRoom();
		return false;
	}
	SurfaceTransform = From;
	Visitor = &InPawn;
	bInside = true;
	return true;
}

bool UMineSubsystem::Leave()
{
	if (!bInside) return false;
	bInside = false;
	if (APawn* Pawn = Visitor.Get())
	{
		Halt(*Pawn);
		// They stood there, so there is room.
		Pawn->TeleportTo(SurfaceTransform.GetLocation(), SurfaceTransform.Rotator(), false, true);
	}
	Visitor.Reset();
	CloseRoom();
	return true;
}

void UMineSubsystem::Halt(APawn& InPawn)
{
	if (auto* Controller = InPawn.GetController()) Controller->StopMovement();
	if (auto* Movement = InPawn.GetMovementComponent()) Movement->StopMovementImmediately();
}

void UMineSubsystem::CloseRoom()
{
	if (Room) Room->Destroy();
	Room = nullptr;
}

void UMineSubsystem::HandleNight(int32 InDay)
{
	Leave();
}

void UMineSubsystem::Restore(const FSavedMine& InMine)
{
	bInside = false;
	Visitor.Reset();
	CloseRoom();
	Mine = InMine;
}
