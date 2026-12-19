// Dev console commands that measure how smoothly a big map loads and streams (roadmap step 8):
//   CFG.Stream.Watch [Ms]             logs every frame longer than Ms (default 50) from now on
//   CFG.Stream.Run [Speed] [Seconds]  glides the farmer over the map at Speed cm/s (default 1200) for
//                                     Seconds (default 60), then logs the frame times
// The glide is a straight line across the map that turns back at the edges, so two runs on the same
// seed cross the same chunks, whatever trees and water are in the way. For a run without a console:
//   -ExecCmds="t.MaxFPS 0, CFG.Stream.Watch" -CFGExecAfter="60:CFG.Stream.Run 1200 60;130:quit"

#include "FarmSaveSubsystem.h"
#include "TerrainSettings.h"
#include "TileGrid.h"
#include "TileTerrain.h"
#include "TileWorldSubsystem.h"

#include "Containers/Ticker.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMemory.h"

#if !UE_BUILD_SHIPPING

DEFINE_LOG_CATEGORY_STATIC(LogCFGStreaming, Log, All);

namespace StreamingMeasurePrivate
{
	constexpr double MillisecondsPerSecond = 1000.0;

	// Frame times by the clock: the engine's own delta is clamped and smoothed.
	struct FFrameClock
	{
		double Last = 0.0;

		double NextMs()
		{
			const auto Now = FPlatformTime::Seconds();
			const auto Elapsed = Last > 0.0 ? (Now - Last) * MillisecondsPerSecond : 0.0;
			Last = Now;
			return Elapsed;
		}
	};

	struct FRun
	{
		TWeakObjectPtr<UWorld> World;
		FFrameClock Clock;
		FVector2D Direction = FVector2D::ZeroVector;
		double Speed = 0.0;
		double SecondsLeft = 0.0;
		double Travelled = 0.0;
		TArray<double> Frames;
	};

	FTSTicker::FDelegateHandle WatchTicker;
	FTSTicker::FDelegateHandle RunTicker;

	double Percentile(const TArray<double>& InSorted, double InShare)
	{
		return InSorted[FMath::Clamp(FMath::CeilToInt32(InShare * InSorted.Num()) - 1, 0, InSorted.Num() - 1)];
	}

	void LogRun(FRun& InRun)
	{
		if (InRun.Frames.IsEmpty()) return;
		auto& Frames = InRun.Frames;
		const auto Over = [&Frames](double InMs)
		{
			int32 Count = 0;
			for (const auto Frame : Frames) if (Frame > InMs) ++Count;
			return Count;
		};
		Frames.Sort();
		UE_LOG(LogCFGStreaming, Display,
			TEXT("Stream run: %d frames over %.0f m, median %.2f ms, p95 %.2f, p99 %.2f, longest %.2f; ")
			TEXT("over 16.7 ms %d, over 33 ms %d, over 50 ms %d; memory %.2f GB, peak %.2f GB"),
			Frames.Num(), InRun.Travelled / 100.0, Percentile(Frames, 0.5), Percentile(Frames, 0.95),
			Percentile(Frames, 0.99), Frames.Last(), Over(16.7), Over(33.0), Over(50.0),
			FPlatformMemory::GetStats().UsedPhysical / 1073741824.0, FPlatformMemory::GetStats().PeakUsedPhysical / 1073741824.0);
	}

	// Moves the farmer on by one frame. False when the run is over.
	bool Step(FRun& InOutRun)
	{
		auto* World = InOutRun.World.Get();
		const auto* Tiles = World ? World->GetSubsystem<UTileWorldSubsystem>() : nullptr;
		const auto* Player = World ? World->GetFirstPlayerController() : nullptr;
		APawn* Pawn = Player ? Player->GetPawn() : nullptr;
		if (!Tiles || !Tiles->HasTiles() || !Pawn) return false;

		const auto Ms = InOutRun.Clock.NextMs();
		if (Ms <= 0.0) return true;
		InOutRun.Frames.Add(Ms);
		InOutRun.SecondsLeft -= Ms / MillisecondsPerSecond;

		const auto& Grid = Tiles->GetGrid();
		const auto& Layout = Grid.GetLayout();
		const auto Margin = 10.0 * Layout.TileSize;
		const auto Distance = InOutRun.Speed * Ms / MillisecondsPerSecond;
		auto Point = FVector2D(Pawn->GetActorLocation()) + InOutRun.Direction * Distance;
		for (int32 Axis = 0; Axis < 2; ++Axis)
		{
			const auto Min = Layout.Origin[Axis] + Margin;
			const auto Max = Layout.Origin[Axis] + (Axis == 0 ? Layout.Size.X : Layout.Size.Y) * Layout.TileSize - Margin;
			if (Point[Axis] < Min) InOutRun.Direction[Axis] = FMath::Abs(InOutRun.Direction[Axis]);
			if (Point[Axis] > Max) InOutRun.Direction[Axis] = -FMath::Abs(InOutRun.Direction[Axis]);
			Point[Axis] = FMath::Clamp(Point[Axis], Min, Max);
		}
		InOutRun.Travelled += Distance;

		const auto GroundZ = TileTerrain::GetSurfaceZ(Grid, GetDefault<UTerrainSettings>()->Shape, Point);
		const auto Height = Pawn->GetDefaultHalfHeight() + 5.0;
		Pawn->SetActorLocation(FVector(Point, GroundZ + Height), false, nullptr, ETeleportType::TeleportPhysics);
		return InOutRun.SecondsLeft > 0.0;
	}

	void Run(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		const auto* Tiles = InWorld ? InWorld->GetSubsystem<UTileWorldSubsystem>() : nullptr;
		const auto* Player = InWorld ? InWorld->GetFirstPlayerController() : nullptr;
		const APawn* Pawn = Player ? Player->GetPawn() : nullptr;
		if (!Tiles || !Tiles->HasTiles() || !Pawn)
		{
			UE_LOG(LogCFGStreaming, Warning, TEXT("Needs a game with tiles and the farmer"));
			return;
		}

		const auto State = MakeShared<FRun>();
		State->World = InWorld;
		State->Speed = InArgs.Num() > 0 ? FMath::Max(1.0, FCString::Atod(*InArgs[0])) : 1200.0;
		State->SecondsLeft = InArgs.Num() > 1 ? FMath::Max(1.0, FCString::Atod(*InArgs[1])) : 60.0;

		// Towards the far corner, a little off the diagonal so chunk borders are crossed one at a time.
		const auto Centre = FVector2D(Tiles->GetLayout().GetWorldBounds(0).GetCenter());
		const auto ToCentre = Centre - FVector2D(Pawn->GetActorLocation());
		State->Direction = FVector2D(ToCentre.X < 0.0 ? -1.0 : 1.0, ToCentre.Y < 0.0 ? -0.6 : 0.6).GetSafeNormal();

		const auto Size = Tiles->GetGrid().GetSize();
		UE_LOG(LogCFGStreaming, Display, TEXT("Stream run starts at %s on %d x %d, map %08x, %.0f cm/s for %.0f s"),
			*Pawn->GetActorLocation().ToCompactString(), Size.X, Size.Y,
			UFarmSaveSubsystem::HashTiles(Tiles->GetGrid().GetTiles()), State->Speed, State->SecondsLeft);

		FTSTicker::RemoveTicker(RunTicker);
		RunTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([State](float)
		{
			if (Step(*State)) return true;
			LogRun(*State);
			return false;
		}));
	}

	void Watch(const TArray<FString>& InArgs)
	{
		const auto Limit = InArgs.IsEmpty() ? 50.0 : FCString::Atod(*InArgs[0]);
		FTSTicker::RemoveTicker(WatchTicker);
		WatchTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
			[Limit, Clock = FFrameClock()](float) mutable
			{
				const auto Ms = Clock.NextMs();
				if (Ms > Limit) UE_LOG(LogCFGStreaming, Display, TEXT("Long frame: %.1f ms"), Ms);
				return true;
			}));
	}

	FAutoConsoleCommandWithWorldAndArgs RunCommand(TEXT("CFG.Stream.Run"),
		TEXT("CFG.Stream.Run [Speed] [Seconds]: glides the farmer over the map and logs the frame times."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Run));
	FAutoConsoleCommand WatchCommand(TEXT("CFG.Stream.Watch"),
		TEXT("CFG.Stream.Watch [Ms]: logs every frame longer than Ms (default 50) from now on."),
		FConsoleCommandWithArgsDelegate::CreateStatic(&Watch));
}

#endif
