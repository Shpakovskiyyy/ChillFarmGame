#include "FarmerBodyComponent.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Character.h"
#include "Misc/PackageName.h"


namespace
{
	const TCHAR* s_OriginalFarmerPath = TEXT("/Game/ChillFarmGame/Characters/Farmer/SK_Farmer.SK_Farmer");
	const FName s_HatSocket(TEXT("head_hat"));
	// The head's shape for wearing a hat: the hair is pressed in.
	const FName s_UnderHatMorph(TEXT("UnderHat"));
}


bool UFarmerBodyComponent::Wear(const FFarmerLook& InLook)
{
	auto* Body = GetBody();
	auto* Torso = LoadObject<USkeletalMesh>(nullptr, *FarmerLooks::PartPath(InLook.Torso, TEXT("Torso")));
	if (!Body || !Torso) return false;

	Body->EmptyOverrideMaterials();
	Body->SetSkeletalMesh(Torso);

	const auto Dress = [this](TObjectPtr<USkeletalMeshComponent>& InOutPart, FName InFarmer, const TCHAR* InSlot)
	{
		auto* Part = FollowingPart(InOutPart, InSlot);
		Part->EmptyOverrideMaterials();
		Part->SetSkeletalMesh(LoadObject<USkeletalMesh>(nullptr, *FarmerLooks::PartPath(InFarmer, InSlot)));
		return Part;
	};
	auto* HeadPart = Dress(Head, InLook.Head, TEXT("Head"));
	Dress(Legs, InLook.Legs, TEXT("Legs"));
	Dress(Feet, InLook.Feet, TEXT("Feet"));
	// Only the farmers have straps: a torso without them wears the pack as it is.
	const auto StrapsPath = FarmerLooks::PartPath(InLook.Torso, TEXT("Straps"));
	auto* StrapsPart = FollowingPart(Straps, TEXT("Straps"));
	StrapsPart->SetSkeletalMesh(FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(StrapsPath))
		? LoadObject<USkeletalMesh>(nullptr, *StrapsPath) : nullptr);

	RemoveHanging();
	const auto HatPath = FarmerLooks::HatPath(InLook.Hat);
	if (!HatPath.IsEmpty()) HangingPart(HatPath, s_HatSocket);
	HeadPart->SetMorphTarget(s_UnderHatMorph, HatPath.IsEmpty() ? 0.f : 1.f);
	for (const auto& Extra : InLook.Extras) HangingPart(FarmerLooks::ExtraPath(Extra), s_HatSocket);
	return true;
}

void UFarmerBodyComponent::WearOriginal()
{
	auto* Body = GetBody();
	auto* Original = LoadObject<USkeletalMesh>(nullptr, s_OriginalFarmerPath);
	if (!Body || !Original) return;

	RemoveHanging();
	for (auto* Part : { Head.Get(), Legs.Get(), Feet.Get(), Straps.Get() }) if (Part) Part->SetSkeletalMesh(nullptr);
	Body->EmptyOverrideMaterials();
	Body->SetSkeletalMesh(Original);
}

bool UFarmerBodyComponent::HasStraps() const
{
	return Straps && Straps->GetSkeletalMeshAsset();
}

USkeletalMeshComponent* UFarmerBodyComponent::GetBody() const
{
	const auto* Character = Cast<ACharacter>(GetOwner());
	return Character ? Character->GetMesh() : nullptr;
}

USkeletalMeshComponent* UFarmerBodyComponent::FollowingPart(TObjectPtr<USkeletalMeshComponent>& InOutPart, FName InName)
{
	if (InOutPart) return InOutPart;

	auto* Body = GetBody();
	InOutPart = NewObject<USkeletalMeshComponent>(GetOwner(), FName(*(TEXT("FarmerBody") + InName.ToString())));
	InOutPart->SetupAttachment(Body);
	InOutPart->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	InOutPart->SetGenerateOverlapEvents(false);
	InOutPart->RegisterComponent();
	// A part has no physics asset, so its own bounds stay where the bind pose left it: a lifted foot would be
	// culled with the floor it left.
	InOutPart->bUseBoundsFromLeaderPoseComponent = true;
	InOutPart->SetLeaderPoseComponent(Body);
	return InOutPart;
}

UStaticMeshComponent* UFarmerBodyComponent::HangingPart(const FString& InMeshPath, FName InSocket)
{
	auto* Part = NewObject<UStaticMeshComponent>(GetOwner());
	Part->SetupAttachment(GetBody(), InSocket);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetGenerateOverlapEvents(false);
	Part->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, *InMeshPath));
	Part->RegisterComponent();
	Hanging.Add(Part);
	return Part;
}

void UFarmerBodyComponent::RemoveHanging()
{
	for (auto& Part : Hanging) if (Part) Part->DestroyComponent();
	Hanging.Reset();
}
