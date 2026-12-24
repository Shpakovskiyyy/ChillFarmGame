// Dev console commands for looking at the farmers and what they hold in a running game (D88):
//   CFG.Farmer.Look Name       wears a farmer (YoungFarmer, GirlFarmer, BeardedFarmer; the villagers' Fisher,
//                              Beekeeper, Carpenter), or Farmer for the old one-piece one
//   CFG.Farmer.Look Head Torso Legs Feet   mixes their parts
//   CFG.Farmer.Hold Id         holds axe, hoe, pickaxe, fishing_rod, watering_can, harvest_basket or seed_bag,
//                              nothing (none), or the selected tool again (auto)
//   CFG.Farmer.Pose Action At  freezes a farm action (till, water, plant, harvest) at that share of its clip
//   CFG.Farmer.View Yaw Pitch Distance [Height] [Bone]  looks at the farmer, or at that bone, from that side
//                              (yaw 0: from the front); without arguments, the game camera again
//   CFG.Farmer.Home            remembers where the farmer stands; from then on brings them back there
//   CFG.Farmer.Pose none       lets go of a frozen pose
//   CFG.Farmer.Clearance Label Seconds   logs how near the held thing comes to the body over that long

#include "ChillFarmGameCharacter.h"
#include "FarmerClearance.h"
#include "HeldToolComponent.h"
#include "TileFarming.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Containers/Ticker.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

#if !UE_BUILD_SHIPPING

DEFINE_LOG_CATEGORY_STATIC(LogCFGFarmerLook, Log, All);

namespace FarmerLookDebugPrivate
{
	TWeakObjectPtr<ACameraActor> ViewCamera;

	APlayerController* GetController(const UWorld* InWorld)
	{
		return InWorld ? InWorld->GetFirstPlayerController() : nullptr;
	}

	AChillFarmGameCharacter* GetFarmer(const UWorld* InWorld)
	{
		const auto* Controller = GetController(InWorld);
		return Controller ? Cast<AChillFarmGameCharacter>(Controller->GetPawn()) : nullptr;
	}

	void Look(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		auto* Farmer = GetFarmer(InWorld);
		if (!Farmer || InArgs.IsEmpty()) return;

		if (InArgs[0] == TEXT("Farmer"))
		{
			Farmer->ShowOriginalFarmer();
			return;
		}

		// One name: everything of that farmer. Four: head, torso, legs and feet, the hat going with the head.
		auto Wanted = FarmerLooks::Of(FName(*InArgs[0]));
		if (InArgs.Num() >= 4)
		{
			Wanted.Head = Wanted.Hat = FName(*InArgs[0]);
			Wanted.Torso = FName(*InArgs[1]);
			Wanted.Legs = FName(*InArgs[2]);
			Wanted.Feet = FName(*InArgs[3]);
		}
		Farmer->WearUnchecked(Wanted);
		UE_LOG(LogCFGFarmerLook, Display, TEXT("Wearing %s"), *Farmer->GetLook().Torso.ToString());
	}

	void Hold(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		auto* Farmer = GetFarmer(InWorld);
		if (!Farmer || InArgs.IsEmpty()) return;

		TOptional<FName> Item;
		if (InArgs[0] != TEXT("auto")) Item = InArgs[0] == TEXT("none") ? FName(NAME_None) : FName(*InArgs[0]);
		Farmer->GetHeldTool()->ForceItem(Item);
	}

	void Pose(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		auto* Farmer = GetFarmer(InWorld);
		if (!Farmer || InArgs.IsEmpty()) return;

		if (InArgs[0] == TEXT("none"))
		{
			if (auto* Playing = Farmer->GetMesh()->GetAnimInstance()) Playing->Montage_Stop(0.1f);
			return;
		}
		if (InArgs.Num() < 2) return;

		using TileFarming::EFarmAction;
		const auto Action = InArgs[0] == TEXT("water") ? EFarmAction::Water : InArgs[0] == TEXT("plant") ? EFarmAction::Plant
			: InArgs[0] == TEXT("harvest") ? EFarmAction::Harvest : EFarmAction::Till;
		Farmer->PlayFarmAction(Action);

		auto* Anim = Farmer->GetMesh()->GetAnimInstance();
		auto* Montage = Anim ? Anim->GetCurrentActiveMontage() : nullptr;
		if (!Montage) return;

		// A play rate near zero holds the pose and still counts as playing.
		Anim->Montage_SetPosition(Montage, Montage->GetPlayLength() * FCString::Atof(*InArgs[1]));
		Anim->Montage_SetPlayRate(Montage, 0.0001f);
	}

	TOptional<FTransform> Home;

	void GoHome(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		auto* Farmer = GetFarmer(InWorld);
		if (!Farmer) return;

		if (!Home)
		{
			Home = Farmer->GetActorTransform();
			return;
		}
		Farmer->GetCharacterMovement()->StopMovementImmediately();
		Farmer->SetActorTransform(*Home, false, nullptr, ETeleportType::TeleportPhysics);
	}

	void View(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		auto* Farmer = GetFarmer(InWorld);
		auto* Controller = GetController(InWorld);
		if (!Farmer) return;

		if (InArgs.Num() < 3)
		{
			Controller->SetViewTarget(Farmer);
			return;
		}

		auto* Camera = ViewCamera.Get();
		if (!Camera)
		{
			Camera = InWorld->SpawnActor<ACameraActor>();
			ViewCamera = Camera;
		}
		constexpr float ViewFieldOfView = 30.f;
		Camera->GetCameraComponent()->SetFieldOfView(ViewFieldOfView);
		Camera->GetCameraComponent()->SetConstraintAspectRatio(false);

		const auto Yaw = Farmer->GetActorRotation().Yaw + FCString::Atof(*InArgs[0]);
		const auto Pitch = FCString::Atof(*InArgs[1]);
		const auto Distance = FCString::Atof(*InArgs[2]);
		const auto Height = InArgs.Num() > 3 ? FCString::Atof(*InArgs[3]) : 0.f;
		const auto Base = InArgs.Num() > 4 ? Farmer->GetMesh()->GetSocketLocation(FName(*InArgs[4])) : Farmer->GetActorLocation();
		const auto Target = Base + FVector(0.f, 0.f, Height);
		const auto Out = FRotator(Pitch, Yaw, 0.f).Vector();
		Camera->SetActorLocationAndRotation(Target + Out * Distance, (-Out).Rotation());
		// Follows while the farmer walks.
		Camera->AttachToActor(Farmer, FAttachmentTransformRules::KeepWorldTransform);
		Controller->SetViewTarget(Camera);
	}

	void Clearance(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		TWeakObjectPtr<AChillFarmGameCharacter> Farmer = GetFarmer(InWorld);
		if (!Farmer.IsValid() || InArgs.Num() < 2) return;

		const auto Label = InArgs[0];
		auto Left = FCString::Atof(*InArgs[1]);
		auto Least = TNumericLimits<float>::Max();
		auto Frames = 0;
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([=](float InDelta) mutable
		{
			const auto* Item = Farmer.IsValid() ? Farmer->GetHeldTool()->GetShownItem() : nullptr;
			if (Item)
			{
				TArray<USkeletalMeshComponent*> Parts;
				Farmer->GetComponents(Parts);
				Parts.RemoveAll([&Farmer](const USkeletalMeshComponent* InPart)
				{
					const auto Name = InPart->GetName();
					return InPart != Farmer->GetMesh() && !Name.Contains(TEXT("Legs")) && !Name.Contains(TEXT("Feet"));
				});
				Least = FMath::Min(Least, FarmerClearance::Gap(*Farmer->GetHeldTool(), Parts,
					Item->Hand == EFarmerHand::Left ? TEXT("_l") : TEXT("_r")));
				++Frames;
			}
			Left -= InDelta;
			if (Left > 0.f) return true;

			UE_LOG(LogCFGFarmerLook, Display, TEXT("Clearance %s: %.2f cm over %d frames"), *Label, Least, Frames);
			return false;
		}));
	}

	FAutoConsoleCommandWithWorldAndArgs ClearanceCommand(TEXT("CFG.Farmer.Clearance"), TEXT("Measures the held thing against the body"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Clearance));
	FAutoConsoleCommandWithWorldAndArgs LookCommand(TEXT("CFG.Farmer.Look"), TEXT("Wears a modular farmer"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Look));
	FAutoConsoleCommandWithWorldAndArgs HoldCommand(TEXT("CFG.Farmer.Hold"), TEXT("Puts a tool in the farmer's hand"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Hold));
	FAutoConsoleCommandWithWorldAndArgs PoseCommand(TEXT("CFG.Farmer.Pose"), TEXT("Freezes a farm action"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Pose));
	FAutoConsoleCommandWithWorldAndArgs HomeCommand(TEXT("CFG.Farmer.Home"), TEXT("Brings the farmer back to a remembered spot"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&GoHome));
	FAutoConsoleCommandWithWorldAndArgs ViewCommand(TEXT("CFG.Farmer.View"), TEXT("Looks at the farmer"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&View));
}

#endif // !UE_BUILD_SHIPPING
