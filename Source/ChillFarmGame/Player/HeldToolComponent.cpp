#include "HeldToolComponent.h"

#include "FarmerAnimInstance.h"
#include "FarmerComponent.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Pawn.h"


namespace
{
	const FName s_HeldSocketRight(TEXT("hand_r_tool"));
	const FName s_HeldSocketLeft(TEXT("hand_l_tool"));

	// cm up the shaft from the leading hand: the handles run from there to the heads at 29 cm and more.
	constexpr double OffHandNearest = 10.0;
	constexpr double OffHandFarthest = 22.0;

	// Degrees from straight down that a hanging thing settles at, away from the leg.
	// Degrees a hanging thing leans away from the body, standing and at a run, where the knees come up under it.
	constexpr double HangOutward = 20.0;
	constexpr double HangOutwardRunning = 46.0;
	// The speed (cm/s) from which it leans all of that, and how fast it gets there (share a second).
	constexpr double RunningSpeed = 250.0;
	constexpr float SwingOutSpeed = 4.f;
}


namespace HeldItems
{
	const FHeldItemLook* Find(FName InId)
	{
		static const FHeldItemLook Looks[] = {
			{ TEXT("axe"),            EFarmerHand::Right, FRotator::ZeroRotator, FVector::ZeroVector, 0.f, true, 0.f, 6.f },
			// Slid along the shaft towards the head, or the end behind the hand runs into the body mid swing.
			{ TEXT("hoe"),            EFarmerHand::Right, FRotator::ZeroRotator, FVector(0.f, 0.f, 8.f), 0.f, true, 0.f, 6.f },
			{ TEXT("pickaxe"),        EFarmerHand::Right, FRotator::ZeroRotator, FVector::ZeroVector, 0.f, true, 0.f, 6.f },
			{ TEXT("fishing_rod"),    EFarmerHand::Right },
			// Its handle lies where the grip closes: any shift or turn here pushes it out of the fist.
			{ TEXT("watering_can"),   EFarmerHand::Right },
			// Carried beside the hip on a bent arm, a little under full size: at that the shortest farmer's knees
			// cleared it at a run.
			{ TEXT("harvest_basket"), EFarmerHand::Left,  FRotator(0.f, -14.f, 0.f), FVector::ZeroVector, 0.f, false, 0.8f, 0.f, 1.f, 0.85f },
			// Hooked by the cord loop on its side, the sack hanging under the fist.
			{ TEXT("seed_bag"),       EFarmerHand::Left,  FRotationMatrix::MakeFromXZ(-FVector::XAxisVector, FVector::YAxisVector).Rotator(),
				FVector(0.f, 3.f, 0.f), 12.f },
		};
		for (const auto& Look : Looks) if (Look.Id == InId) return &Look;
		return nullptr;
	}

	FQuat RollToward(const FQuat& InRotation, const FQuat& InNeutral, const FVector& InShaft)
	{
		FQuat Swing, Twist;
		(InNeutral * InRotation.Inverse()).ToSwingTwist(InShaft, Swing, Twist);
		return Twist * InRotation;
	}

	FQuat HangRotation(const FQuat& InMesh, const FVector& InBail, const FVector& InDown, float InShare)
	{
		const auto Down = InMesh.RotateVector(FVector::YAxisVector);
		const auto From = FVector::VectorPlaneProject(Down, InBail).GetSafeNormal();
		const auto To = FVector::VectorPlaneProject(InDown, InBail).GetSafeNormal();
		auto Result = InMesh;
		if (!From.IsZero() && !To.IsZero())
			Result = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(From, To), InShare) * Result;
		const auto Rest = FQuat::FindBetweenNormals(Result.RotateVector(FVector::YAxisVector), InDown.GetSafeNormal());
		return FQuat::Slerp(FQuat::Identity, Rest, 0.5f * InShare) * Result;
	}

	FName IdFor(EFarmTool InTool)
	{
		switch (InTool)
		{
			case EFarmTool::Hoe:         return TEXT("hoe");
			case EFarmTool::WateringCan: return TEXT("watering_can");
			case EFarmTool::Seeds:       return TEXT("seed_bag");
			case EFarmTool::Axe:         return TEXT("axe");
			case EFarmTool::Pickaxe:     return TEXT("pickaxe");
			case EFarmTool::Rod:         return TEXT("fishing_rod");
			default:                     return NAME_None;
		}
	}

	FName GripAnimFor(const FString& InBodyMeshName)
	{
		FString Model = InBodyMeshName;
		if (!Model.RemoveFromStart(TEXT("SK_")) || !Model.RemoveFromEnd(TEXT("_Torso")) || Model.IsEmpty()) return NAME_None;
		return FName(*(TEXT("A_Farmer_Grip_") + Model));
	}

	FTransform OffHandGrip(const FTransform& InMain, const FTransform& InFree)
	{
		const auto Shaft = InMain.GetUnitAxis(EAxis::Z);
		const auto Along = FMath::Clamp(FVector::DotProduct(InFree.GetLocation() - InMain.GetLocation(), Shaft),
			OffHandNearest, OffHandFarthest);
		const auto Knuckles = InFree.GetUnitAxis(EAxis::Z);
		const auto Wanted = FVector::DotProduct(Knuckles, Shaft) >= 0.0 ? Shaft : -Shaft;
		const auto Rotation = FQuat::FindBetweenNormals(Knuckles, Wanted) * InFree.GetRotation();
		return FTransform(Rotation, InMain.GetLocation() + Shaft * Along);
	}

	float ReachWeight(double InStretch, double InTurn)
	{
		const auto Arm = 1.0 - FMath::SmoothStep(0.9, 0.98, InStretch);
		const auto Wrist = 1.0 - FMath::SmoothStep(60.0, 90.0, InTurn);
		return static_cast<float>(Arm * Wrist);
	}
}


UHeldToolComponent::UHeldToolComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// After the pose: a hanging thing is turned by where the hand ended up.
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);

	const auto Add = [this](const TCHAR* InId, const TCHAR* InAsset)
	{
		const auto Path = FString::Printf(TEXT("/Game/ChillFarmGame/Tools/%s.%s"), InAsset, InAsset);
		Meshes.Add(InId, TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(Path)));
	};
	Add(TEXT("axe"), TEXT("SM_Axe"));
	Add(TEXT("hoe"), TEXT("SM_Hoe"));
	Add(TEXT("pickaxe"), TEXT("SM_Pickaxe"));
	Add(TEXT("fishing_rod"), TEXT("SM_FishingRod"));
	Add(TEXT("watering_can"), TEXT("SM_WateringCan"));
	Add(TEXT("harvest_basket"), TEXT("SM_HarvestBasket"));
	Add(TEXT("seed_bag"), TEXT("SM_SeedBag"));
}

void UHeldToolComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	const auto Wanted = WantedItem();
	if (Wanted != (Shown ? Shown->Id : NAME_None)) Show(Wanted);
	const auto* Owner = GetOwner();
	const auto Running = Owner ? FMath::Clamp(Owner->GetVelocity().Size2D() / RunningSpeed, 0.0, 1.0) : 0.0;
	Swung = FMath::FInterpConstantTo(Swung, static_cast<float>(Running), DeltaTime, SwingOutSpeed);
	Hang();
}

void UHeldToolComponent::Hang()
{
	const auto* Body = GetAttachParent();
	const auto* Owner = GetOwner();
	if (!Shown || Shown->Hang <= 0.f || !Body || !Owner) return;

	const auto Socket = Body->GetSocketQuaternion(GetAttachSocketName());
	const auto Side = Shown->Hand == EFarmerHand::Right ? 1.0 : -1.0;
	const auto Out = FMath::DegreesToRadians(FMath::Lerp(HangOutward, HangOutwardRunning, double(Swung)));
	const auto Down = Owner->GetActorQuat().RotateVector(FVector(0.0, Side * FMath::Sin(Out), -FMath::Cos(Out)));
	SetWorldRotation(HeldItems::HangRotation(Socket * Shown->Rotation.Quaternion(),
		Socket.RotateVector(FVector::ZAxisVector), Down, Shown->Hang));
}

FName UHeldToolComponent::WantedItem() const
{
	if (Forced.IsSet()) return Forced.GetValue();

	// A farm action can be done with a tool that is not the selected one (the tile wheel): show that one.
	const auto* Body = Cast<USkeletalMeshComponent>(GetAttachParent());
	const auto* Anim = Body ? Cast<UFarmerAnimInstance>(Body->GetAnimInstance()) : nullptr;
	if (Anim) if (const auto Acting = Anim->GetActingTool()) return HeldItems::IdFor(*Acting);

	const auto* Pawn = Cast<APawn>(GetOwner());
	const auto* Controller = Pawn ? Pawn->GetController() : nullptr;
	const auto* Farmer = Controller ? Controller->FindComponentByClass<UFarmerComponent>() : nullptr;
	return Farmer ? HeldItems::IdFor(Farmer->GetSelectedSlot().Tool) : NAME_None;
}

void UHeldToolComponent::Show(FName InId)
{
	Shown = nullptr;
	SetStaticMesh(nullptr);

	const auto* Look = HeldItems::Find(InId);
	auto* Body = Cast<USkeletalMeshComponent>(GetAttachParent());
	if (!Look || !Body) return;

	// A body without hand sockets holds nothing.
	const auto Socket = Look->Hand == EFarmerHand::Right ? s_HeldSocketRight : s_HeldSocketLeft;
	if (!Body->DoesSocketExist(Socket)) return;

	const auto* Mesh = Meshes.Find(Look->Id);
	auto* Loaded = Mesh ? Mesh->LoadSynchronous() : nullptr;
	if (!Loaded) return;

	AttachToComponent(Body, FAttachmentTransformRules::SnapToTargetNotIncludingScale, Socket);
	SetRelativeLocationAndRotation(Look->Offset, Look->Rotation);
	SetStaticMesh(Loaded);
	SetRelativeScale3D(FVector(Look->Scale));
	Shown = Look;
}
