#include "ChillFarmGame.h"

#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Modules/ModuleManager.h"


namespace ChillFarmGamePrivate
{
	// -CFGExecAfter="<seconds>:<command>;<seconds>:<command>" runs console commands that many seconds
	// after the first game world is created (before its map is generated), for measuring and checking a -game run without a console
	// (e.g. "50:CFG.WorldFill.ClearAround 6;70:CFG.WorldFill.Report").
	class FDelayedCommands
	{
	public:
		void Start()
		{
			FString Spec;
			if (!FParse::Value(FCommandLine::Get(), TEXT("CFGExecAfter="), Spec, /*bShouldStopOnSeparator=*/false)) return;
			Spec.ParseIntoArray(Entries, TEXT(";"));
			if (!Entries.IsEmpty()) WorldHandle = FWorldDelegates::OnPostWorldInitialization.AddRaw(this, &FDelayedCommands::HandleWorldInitialized);
		}

		void Stop()
		{
			FWorldDelegates::OnPostWorldInitialization.Remove(WorldHandle);
			for (const FTSTicker::FDelegateHandle& Handle : Tickers) FTSTicker::RemoveTicker(Handle);
			Tickers.Reset();
		}

	private:
		void HandleWorldInitialized(UWorld* InWorld, const UWorld::InitializationValues InValues)
		{
			if (!InWorld || !InWorld->IsGameWorld()) return;
			FWorldDelegates::OnPostWorldInitialization.Remove(WorldHandle);
			for (const FString& Entry : Entries)
			{
				FString Seconds;
				FString Command;
				if (!Entry.Split(TEXT(":"), &Seconds, &Command)) continue;

				Tickers.Add(FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Command](float)
				{
					UWorld* GameWorld = nullptr;
					for (const FWorldContext& Context : GEngine->GetWorldContexts())
					{
						if (Context.World() && Context.World()->IsGameWorld()) GameWorld = Context.World();
					}
					UE_LOG(LogChillFarmGame, Display, TEXT("-CFGExecAfter: %s"), *Command);
					// Through the player, like the console, so cheats (EnableCheats, BugItGo) work too.
					if (APlayerController* Player = GameWorld ? GameWorld->GetFirstPlayerController() : nullptr)
					{
						Player->ConsoleCommand(Command);
					}
					else
					{
						GEngine->Exec(GameWorld, *Command);
					}
					return false;
				}), FCString::Atof(*Seconds)));
			}
		}

		TArray<FString> Entries;
		FDelegateHandle WorldHandle;
		TArray<FTSTicker::FDelegateHandle> Tickers;
	};

	class FChillFarmGameModule : public FDefaultGameModuleImpl
	{
	public:
		virtual void StartupModule() override { DelayedCommands.Start(); }
		virtual void ShutdownModule() override { DelayedCommands.Stop(); }

	private:
		FDelayedCommands DelayedCommands;
	};
}

IMPLEMENT_PRIMARY_GAME_MODULE(ChillFarmGamePrivate::FChillFarmGameModule, ChillFarmGame, "ChillFarmGame");

DEFINE_LOG_CATEGORY(LogChillFarmGame)
