// Dev console commands for checking the wild animals in a running game without a hand on the mouse:
//   CFG.Wildlife.List           what is about, the nearest first, and what the last tick cost
//   CFG.Wildlife.Bring Name     puts a group in front of the farmer (Deer, Rabbit, Fox, Duck, Songbird, Frog)
//   CFG.Wildlife.GoTo Name      puts the farmer near where a group of them lives today
//   CFG.Wildlife.Scare          scares everything from where the farmer stands
//   CFG.Wildlife.Clear          takes them all away; they come back as on a fresh load
//   CFG.Wildlife.Fill           brings groups until the budget is full
//   CFG.Wildlife.Perf [S] [N]   measures the frame without animals and with a full budget in view, in turn,
//                               S seconds each, N times over
//   CFG.Wildlife.Enabled 0|1    a console variable: all off or on

#include "FaunaSubsystem.h"

#include "Containers/Ticker.h"
#include "DynamicRHI.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "RenderTimer.h"

#if !UE_BUILD_SHIPPING

DEFINE_LOG_CATEGORY_STATIC(LogCFGWildlife, Log, All);

namespace FaunaDebugPrivate
{
	UFaunaSubsystem* Find(const UWorld* InWorld)
	{
		auto* Fauna = InWorld ? InWorld->GetSubsystem<UFaunaSubsystem>() : nullptr;
		if (!Fauna) UE_LOG(LogCFGWildlife, Warning, TEXT("No wild animals in this world"));
		return Fauna;
	}

	int32 ReadSpecies(const TArray<FString>& InArgs)
	{
		const int32 Species = InArgs.IsEmpty() ? INDEX_NONE : FaunaSpecies::Find(FName(*InArgs[0]));
		if (Species == INDEX_NONE) UE_LOG(LogCFGWildlife, Warning, TEXT("Name one of Deer, Rabbit, Fox, Duck, Songbird, Frog"));
		return Species;
	}

	void List(UFaunaSubsystem& InFauna)
	{
		UE_LOG(LogCFGWildlife, Display, TEXT("%d groups, %d animals (at most %d and %d), last tick %.2f ms, worst since asked %.2f"),
			InFauna.NumGroups(), InFauna.NumAnimals(), UFaunaSubsystem::MaxGroups, UFaunaSubsystem::MaxAnimals, InFauna.GetLastTickMs(),
			InFauna.TakeWorstTickMs());
		for (const auto& Line : InFauna.Describe()) UE_LOG(LogCFGWildlife, Display, TEXT("  %s"), *Line);
	}

	void Fill(UFaunaSubsystem& InFauna)
	{
		const int32 NumSpecies = FaunaSpecies::GetAll().Num();
		for (int32 Index = 0; Index < UFaunaSubsystem::MaxGroups; ++Index)
		{
			const int32 Species = Index % NumSpecies;
			const int32 Count = FaunaSpecies::GetAll()[Species].MaxCount;
			if (InFauna.NumGroups() >= UFaunaSubsystem::MaxGroups || InFauna.NumAnimals() + Count > UFaunaSubsystem::MaxAnimals) break;
			InFauna.Bring(Species);
		}
	}

	// One stretch of a measurement: all the frames' costs added up.
	struct FCost
	{
		double Frame = 0.0;
		double Game = 0.0;
		double Render = 0.0;
		double Gpu = 0.0;
		double Fauna = 0.0;
		double WorstFauna = 0.0;
		double Animals = 0.0;
		double InView = 0.0;
		int32 Frames = 0;

		void Add(const FCost& InOther)
		{
			Frame += InOther.Frame;
			Game += InOther.Game;
			Render += InOther.Render;
			Gpu += InOther.Gpu;
			Fauna += InOther.Fauna;
			WorstFauna = FMath::Max(WorstFauna, InOther.WorstFauna);
			Animals += InOther.Animals;
			InView += InOther.InView;
			Frames += InOther.Frames;
		}

		FString Text() const
		{
			const double Count = FMath::Max(1, Frames);
			return FString::Printf(TEXT("%d frames, frame %.2f ms, game thread %.2f, render thread %.2f, GPU %.2f, wildlife tick %.3f (worst %.3f), %.0f animals (%.0f in view)"),
				Frames, Frame / Count, Game / Count, Render / Count, Gpu / Count, Fauna / Count, WorstFauna, Animals / Count,
				InView / Count);
		}
	};

	// Alternates between no animals and a full budget, so whatever else the PC is doing hits both alike.
	void Measure(UWorld& InWorld, double InSeconds, int32 InRounds)
	{
		constexpr double SettleSeconds = 3.0;
		struct FRun
		{
			TWeakObjectPtr<UWorld> World;
			FCost Off;
			FCost On;
			FCost Now;
			double Left = 0.0;
			int32 Phase = -1;
		};
		const auto Run = MakeShared<FRun>();
		Run->World = &InWorld;
		const auto Enabled = [](int32 InValue)
		{
			IConsoleManager::Get().FindConsoleVariable(TEXT("CFG.Wildlife.Enabled"))->Set(InValue, ECVF_SetByConsole);
		};

		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Run, InSeconds, InRounds, Enabled](float InDelta)
		{
			auto* World = Run->World.Get();
			auto* Fauna = World ? World->GetSubsystem<UFaunaSubsystem>() : nullptr;
			if (!Fauna) return false;

			const bool bOn = Run->Phase % 2 == 1;
			if (Run->Phase >= 0 && Run->Left < InSeconds)
			{
				Run->Now.Frame += FApp::GetDeltaTime() * 1000.0;
				Run->Now.Game += FPlatformTime::ToMilliseconds(GGameThreadTime);
				Run->Now.Render += FPlatformTime::ToMilliseconds(GRenderThreadTime);
				Run->Now.Gpu += FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0));
				Run->Now.Fauna += bOn ? Fauna->GetLastTickMs() : 0.0;
				Run->Now.WorstFauna = FMath::Max(Run->Now.WorstFauna, bOn ? static_cast<double>(Fauna->GetLastTickMs()) : 0.0);
				Run->Now.Animals += Fauna->NumAnimals();
				Run->Now.InView += Fauna->NumAnimalsInView();
				++Run->Now.Frames;
			}
			Run->Left -= InDelta;
			if (Run->Left > 0.0) return true;

			if (Run->Phase >= 0)
			{
				UE_LOG(LogCFGWildlife, Display, TEXT("Perf %s: %s"), bOn ? TEXT("with") : TEXT("without"), *Run->Now.Text());
				(bOn ? Run->On : Run->Off).Add(Run->Now);
				Run->Now = FCost();
			}
			++Run->Phase;
			if (Run->Phase >= InRounds * 2)
			{
				Enabled(1);
				UE_LOG(LogCFGWildlife, Display, TEXT("Perf total without: %s"), *Run->Off.Text());
				UE_LOG(LogCFGWildlife, Display, TEXT("Perf total with:    %s"), *Run->On.Text());
				return false;
			}
			const bool bNextOn = Run->Phase % 2 == 1;
			Enabled(bNextOn ? 1 : 0);
			if (bNextOn)
			{
				// A tick for the subsystem to wake, then fill it up.
				FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Run](float)
				{
					auto* Later = Run->World.IsValid() ? Run->World->GetSubsystem<UFaunaSubsystem>() : nullptr;
					if (Later) Fill(*Later);
					return false;
				}), 0.5f);
			}
			Run->Left = InSeconds + SettleSeconds;
			return true;
		}));
	}

	FAutoConsoleCommandWithWorld ListCommand(
		TEXT("CFG.Wildlife.List"),
		TEXT("What wild animals are about"),
		FConsoleCommandWithWorldDelegate::CreateStatic([](UWorld* InWorld)
		{
			if (auto* Fauna = Find(InWorld)) List(*Fauna);
		}));

	FAutoConsoleCommandWithWorldAndArgs BringCommand(
		TEXT("CFG.Wildlife.Bring"),
		TEXT("Puts a group of a species in front of the farmer"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic([](const TArray<FString>& InArgs, UWorld* InWorld)
		{
			auto* Fauna = Find(InWorld);
			const int32 Species = ReadSpecies(InArgs);
			if (!Fauna || Species == INDEX_NONE) return;
			const bool bDone = Fauna->Bring(Species);
			UE_LOG(LogCFGWildlife, Display, TEXT("Bring %s: %s"), *InArgs[0], bDone ? TEXT("done") : TEXT("no ground for them near"));
		}));

	FAutoConsoleCommandWithWorldAndArgs GoToCommand(
		TEXT("CFG.Wildlife.GoTo"),
		TEXT("Puts the farmer near a group of a species"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic([](const TArray<FString>& InArgs, UWorld* InWorld)
		{
			auto* Fauna = Find(InWorld);
			const int32 Species = ReadSpecies(InArgs);
			if (!Fauna || Species == INDEX_NONE) return;
			const bool bDone = Fauna->GoTo(Species);
			UE_LOG(LogCFGWildlife, Display, TEXT("GoTo %s: %s"), *InArgs[0], bDone ? TEXT("done") : TEXT("none out at this hour"));
		}));

	FAutoConsoleCommandWithWorld ScareCommand(
		TEXT("CFG.Wildlife.Scare"),
		TEXT("Scares everything from where the farmer stands"),
		FConsoleCommandWithWorldDelegate::CreateStatic([](UWorld* InWorld)
		{
			if (auto* Fauna = Find(InWorld)) Fauna->ScareAll();
		}));

	FAutoConsoleCommandWithWorld ClearCommand(
		TEXT("CFG.Wildlife.Clear"),
		TEXT("Takes all wild animals away"),
		FConsoleCommandWithWorldDelegate::CreateStatic([](UWorld* InWorld)
		{
			if (auto* Fauna = Find(InWorld)) Fauna->Clear();
		}));

	FAutoConsoleCommandWithWorld FillCommand(
		TEXT("CFG.Wildlife.Fill"),
		TEXT("Brings groups until the budget is full"),
		FConsoleCommandWithWorldDelegate::CreateStatic([](UWorld* InWorld)
		{
			if (auto* Fauna = Find(InWorld)) Fill(*Fauna);
		}));

	FAutoConsoleCommandWithWorldAndArgs PerfCommand(
		TEXT("CFG.Wildlife.Perf"),
		TEXT("Measures the frame with and without wild animals"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic([](const TArray<FString>& InArgs, UWorld* InWorld)
		{
			if (!Find(InWorld)) return;
			const double Seconds = InArgs.IsValidIndex(0) ? FCString::Atod(*InArgs[0]) : 8.0;
			const int32 Rounds = InArgs.IsValidIndex(1) ? FCString::Atoi(*InArgs[1]) : 3;
			Measure(*InWorld, Seconds, Rounds);
		}));
}

#endif
