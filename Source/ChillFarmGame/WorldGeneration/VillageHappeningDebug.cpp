// Dev console commands for the small scenes in the home village (VillageHappenings):
//   CFG.Village.Events         what could happen now and with whom, why the others cannot, today's marks and what is over
//   CFG.Village.Event Name     starts one by its id, whatever the day, the hour and the weather. The farmer has to be
//                              in the village with enough people near, and what it is about has to be there
//   CFG.Village.EventStop      ends the one that is running; it comes to nothing
//   CFG.Village.EventAnswer N  takes the N-th offer (0 is the first), as if from the wheel
//   CFG.Village.EventGo [N]    puts the farmer where the scene is: on what lies there, or beside whoever has an offer or
//                              plays first in it. With a number it is beside that villager, scene or not
//   CFG.Village.EventLook      turns the shoulder view to whoever has an offer, or else to the first who plays in it
//   CFG.Village.EventAim N     pushes the right stick to the N-th offer on the open wheel. The use button is held and
//                              let go with Input.+key RightMouseButton and Input.-key, the stick with Gamepad_Right2D
//   CFG.Village.EventClear     forgets every happening and mark, as on a new farm
//   CFG.Village.EventShots 1   a screenshot at every step

#include "ChillFarmGameCharacter.h"
#include "ChillFarmGamePlayerController.h"
#include "FarmStation.h"
#include "RadialMenuWidget.h"
#include "Village.h"
#include "VillageHappenings.h"
#include "VillageLifeSubsystem.h"
#include "VillageStage.h"

#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

#if !UE_BUILD_SHIPPING

DEFINE_LOG_CATEGORY_STATIC(LogCFGHappeningDebug, Log, All);

namespace VillageHappeningDebugPrivate
{
	AVillage* FindHome(UWorld* InWorld)
	{
		if (InWorld) for (TActorIterator<AVillage> It(InWorld); It; ++It) if (It->GetStage()) return *It;
		UE_LOG(LogCFGHappeningDebug, Warning, TEXT("No home village in this world"));
		return nullptr;
	}

	FString GetNames(const AVillage& InVillage, TConstArrayView<int32> InCast)
	{
		TArray<FString> Names;
		for (const int32 Villager : InCast)
		{
			const auto& People = InVillage.GetFolk().People;
			Names.Add(People.IsValidIndex(Villager) ? FString::Printf(TEXT("%s (%d)"), *People[Villager].Name.ToString(), Villager) : TEXT("?"));
		}
		return FString::Join(Names, TEXT(", "));
	}

	void List(UWorld* InWorld)
	{
		const auto* Village = FindHome(InWorld);
		if (!Village) return;
		const auto& Stage = *Village->GetStage();
		if (const auto& Run = Stage.GetRun(); Run.IsRunning())
		{
			UE_LOG(LogCFGHappeningDebug, Display, TEXT("Running: %s, step %s, with %s"), Run.GetHappening()->Id, Run.GetStep()->Id, *GetNames(*Village, Run.GetCast()));
		}
		for (const auto& Happening : VillageHappenings::GetBook())
		{
			TArray<int32> Cast;
			const auto Block = Stage.WhyNot(Happening, false, Cast);
			UE_LOG(LogCFGHappeningDebug, Display, TEXT("%-14s %s%s"), Happening.Id, VillageHappenings::Describe(Block),
				Block == EHappeningBlock::None ? *FString::Printf(TEXT(", with %s"), *GetNames(*Village, Cast)) : TEXT(""));
		}
		const auto& Save = InWorld->GetSubsystem<UVillageLifeSubsystem>()->GetLife().Happenings;
		for (const auto& Mark : Save.Marks)
		{
			UE_LOG(LogCFGHappeningDebug, Display, TEXT("Mark: %s, %s, day %d"), *UEnum::GetValueAsString(Mark.Kind), *GetNames(*Village, { Mark.Who }), Mark.Day);
		}
		for (const auto& Record : Save.Records)
		{
			UE_LOG(LogCFGHappeningDebug, Display, TEXT("Over: day %d, %s, %s, theme %d, with %s"), Record.Day, *Record.Happening.ToString(), *Record.Ending.ToString(), Record.Theme, *GetNames(*Village, Record.Cast));
		}
	}

	void Start(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		const auto* Village = FindHome(InWorld);
		if (!Village || InArgs.IsEmpty()) return;
		const auto* Happening = VillageHappenings::Find(FName(*InArgs[0]));
		if (!Happening)
		{
			UE_LOG(LogCFGHappeningDebug, Warning, TEXT("No event %s: CFG.Village.Events lists them"), *InArgs[0]);
			return;
		}
		// Whoever plays in the scene that ends now is free for this one.
		Village->GetStage()->StopScene();
		TArray<int32> Cast;
		const auto Block = Village->GetStage()->WhyNot(*Happening, true, Cast);
		if (Block != EHappeningBlock::None)
		{
			UE_LOG(LogCFGHappeningDebug, Warning, TEXT("%s cannot start: %s"), Happening->Id, VillageHappenings::Describe(Block));
			return;
		}
		Village->GetStage()->Begin(*Happening, MoveTemp(Cast));
	}

	void Stop(UWorld* InWorld)
	{
		if (const auto* Village = FindHome(InWorld)) Village->GetStage()->StopScene();
	}

	void Answer(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		auto* Life = InWorld ? InWorld->GetSubsystem<UVillageLifeSubsystem>() : nullptr;
		if (!Life || !Life->TakeOffer(InArgs.IsEmpty() ? 0 : FCString::Atoi(*InArgs[0]))) UE_LOG(LogCFGHappeningDebug, Warning, TEXT("No such offer now"));
	}

	// Whoever the farmer can answer now, or else the first who plays in the scene.
	int32 FindPartner(UWorld* InWorld, const AVillage& InVillage)
	{
		const auto Offers = InWorld->GetSubsystem<UVillageLifeSubsystem>()->GetOffers();
		if (!Offers.IsEmpty()) return Offers[0].Villager;
		const auto& Run = InVillage.GetStage()->GetRun();
		return Run.IsRunning() ? Run.GetCast()[0] : INDEX_NONE;
	}

	void Go(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		const auto* Village = FindHome(InWorld);
		if (!Village) return;
		const int32 Villager = InArgs.IsEmpty() ? FindPartner(InWorld, *Village) : FCString::Atoi(*InArgs[0]);
		if (!Village->GetPerson(Villager)) return;
		const auto* Controller = InWorld->GetFirstPlayerController();
		auto* Character = Controller ? Cast<ACharacter>(Controller->GetPawn()) : nullptr;
		if (!Character) return;

		constexpr double Beside = 170.0;
		constexpr double Clearance = 5.0;
		const auto& Stage = *Village->GetStage();
		const auto Prop = InArgs.IsEmpty() ? Stage.GetPropPlace() : TOptional<FVector2D>();
		const auto Goal = Prop.Get(Village->GetLocationOf(Villager));
		for (int32 Side = 0; Side < 8; ++Side)
		{
			const auto Place = Prop.IsSet() ? Goal : Goal + FVector2D(Beside, 0.0).GetRotated(Side * 45.0);
			const FVector Location(Place, Stage.GetGroundZ(Place) + Character->GetDefaultHalfHeight() + Clearance);
			if (!Character->TeleportTo(Location, FVector(Goal - Place, 0.0).Rotation())) continue;
			UE_LOG(LogCFGHappeningDebug, Display, TEXT("Farmer put at (%.0f, %.0f)"), Place.X, Place.Y);
			return;
		}
		UE_LOG(LogCFGHappeningDebug, Warning, TEXT("No room for the farmer at (%.0f, %.0f)"), Goal.X, Goal.Y);
	}

	void Look(UWorld* InWorld)
	{
		const auto* Village = FindHome(InWorld);
		const int32 Partner = Village ? FindPartner(InWorld, *Village) : INDEX_NONE;
		const auto* Controller = InWorld ? InWorld->GetFirstPlayerController() : nullptr;
		auto* Character = Controller ? Cast<AChillFarmGameCharacter>(Controller->GetPawn()) : nullptr;
		if (Partner == INDEX_NONE || !Character || !Controller->PlayerCameraManager) return;

		constexpr double ChestHeight = 120.0;
		const auto Place = Village->GetLocationOf(Partner);
		const FVector Chest(Place, Village->GetStage()->GetGroundZ(Place) + ChestHeight);
		const auto* Camera = Controller->PlayerCameraManager.Get();
		const auto Wanted = (Chest - Camera->GetCameraLocation()).Rotation();
		const auto Turn = (Wanted - Camera->GetCameraRotation()).GetNormalized();
		Character->LookOverShoulder(Turn.Yaw, Turn.Pitch);
	}

	void Aim(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		const auto* Village = FindHome(InWorld);
		const auto* Partner = Village ? Village->GetPerson(FindPartner(InWorld, *Village)) : nullptr;
		auto* Controller = InWorld ? Cast<AChillFarmGamePlayerController>(InWorld->GetFirstPlayerController()) : nullptr;
		if (!Partner || !Controller) return;

		// The same list as the wheel has.
		const auto Options = FarmStations::GetOptions(Partner->GetKind(), Partner->GetStallSeeds(), Partner->MakeContext(Controller->GetFarmer()));
		TArray<int32> Slices;
		for (int32 Slice = 0; Slice < Options.Num(); ++Slice) if (Options[Slice].Verb == EStationVerb::Happening) Slices.Add(Slice);
		const int32 Wanted = InArgs.IsEmpty() ? 0 : FCString::Atoi(*InArgs[0]);
		if (!Slices.IsValidIndex(Wanted))
		{
			UE_LOG(LogCFGHappeningDebug, Warning, TEXT("No such offer on the wheel, which has %d choices"), Options.Num());
			return;
		}
		const auto Angle = RadialMenu::SliceCenterAngle(Slices[Wanted], Options.Num());
		UE_LOG(LogCFGHappeningDebug, Display, TEXT("Aiming at '%s', choice %d of %d"), *Options[Slices[Wanted]].Label.ToString(), Slices[Wanted] + 1, Options.Num());
		Controller->ConsoleCommand(FString::Printf(TEXT("Input.+key Gamepad_Right2D X=%.3f Y=%.3f"), FMath::Sin(Angle), FMath::Cos(Angle)));
	}

	void Clear(UWorld* InWorld)
	{
		Stop(InWorld);
		if (auto* Life = InWorld ? InWorld->GetSubsystem<UVillageLifeSubsystem>() : nullptr) Life->Change().Happenings = FVillageHappeningsSave();
	}

	FAutoConsoleCommandWithWorld ListCommand(TEXT("CFG.Village.Events"),
		TEXT("Logs which village events could happen now, why the others cannot, and what was there before."),
		FConsoleCommandWithWorldDelegate::CreateStatic(&List));
	FAutoConsoleCommandWithWorldAndArgs StartCommand(TEXT("CFG.Village.Event"),
		TEXT("Starts a village event by its id, whatever the day, the hour and the weather."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Start));
	FAutoConsoleCommandWithWorld StopCommand(TEXT("CFG.Village.EventStop"),
		TEXT("Ends the village event that is running."),
		FConsoleCommandWithWorldDelegate::CreateStatic(&Stop));
	FAutoConsoleCommandWithWorldAndArgs AnswerCommand(TEXT("CFG.Village.EventAnswer"),
		TEXT("Takes the N-th offer of the village event that is running."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Answer));
	FAutoConsoleCommandWithWorldAndArgs GoCommand(TEXT("CFG.Village.EventGo"),
		TEXT("Puts the farmer where the village event is, or beside a villager."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Go));
	FAutoConsoleCommandWithWorld LookCommand(TEXT("CFG.Village.EventLook"),
		TEXT("Turns the shoulder view to whoever the farmer can answer."),
		FConsoleCommandWithWorldDelegate::CreateStatic(&Look));
	FAutoConsoleCommandWithWorldAndArgs AimCommand(TEXT("CFG.Village.EventAim"),
		TEXT("Pushes the right stick to the N-th offer on the open wheel."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Aim));
	FAutoConsoleCommandWithWorld ClearCommand(TEXT("CFG.Village.EventClear"),
		TEXT("Forgets every village event and mark."),
		FConsoleCommandWithWorldDelegate::CreateStatic(&Clear));
}

#endif
