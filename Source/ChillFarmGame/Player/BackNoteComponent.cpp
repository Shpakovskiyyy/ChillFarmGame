#include "BackNoteComponent.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Materials/MaterialInstanceDynamic.h"

#define LOCTEXT_NAMESPACE "BackNote"


namespace BackNotePrivate
{
	// Bigger than a sheet of paper is, or nobody could read it from the farming camera.
	constexpr double PaperWidth = 34.0;
	constexpr double PaperHeight = 30.0;
	constexpr double PaperDepth = 0.6;
	// It leans back so that it looks at the camera above.
	constexpr double LeanDegrees = 28.0;
	// Stuck on in a hurry.
	constexpr double CrookedDegrees = -7.0;
	constexpr double LetterHeight = 15.5;
	constexpr double LineOffset = 6.6;
	// Longer than it takes the farmer to stand in a pose after a load.
	constexpr double SettleSeconds = 2.0;

	// The axis of InTransform that points the way InDirection does, in its own space.
	FVector SnapToAxis(const FTransform& InTransform, const FVector& InDirection)
	{
		const auto Local = InTransform.InverseTransformVectorNoScale(InDirection);
		const auto Size = Local.GetAbs();
		if (Size.X >= Size.Y && Size.X >= Size.Z) return FVector(FMath::Sign(Local.X), 0.0, 0.0);
		if (Size.Y >= Size.Z) return FVector(0.0, FMath::Sign(Local.Y), 0.0);
		return FVector(0.0, 0.0, FMath::Sign(Local.Z));
	}
}


void UBackNoteComponent::Show(ACharacter& InCharacter, bool bInShown)
{
	auto* Note = InCharacter.FindComponentByClass<UBackNoteComponent>();
	if (Note && bInShown)
	{
		// After a load the farmer has no pose yet when the note goes on, so it finds its place again.
		if (Note->GetWorld()->GetTimeSeconds() < Note->SettledAt) Note->Place(InCharacter);
		return;
	}
	if (!Note && !bInShown) return;
	if (Note)
	{
		TArray<USceneComponent*> Parts;
		Note->GetChildrenComponents(true, Parts);
		for (auto* Part : Parts) Part->DestroyComponent();
		Note->DestroyComponent();
		return;
	}
	Note = NewObject<UBackNoteComponent>(&InCharacter);
	Note->Stick(InCharacter);
}

void UBackNoteComponent::Place(const ACharacter& InCharacter)
{
	using namespace BackNotePrivate;

	const auto* Pack = CastChecked<USkeletalMeshComponent>(GetAttachParent());
	const auto bPack = Pack != InCharacter.GetMesh();
	// Which way the mesh was modelled does not matter: its axes that point back and up now are those of the note.
	const auto& PackTransform = Pack->GetComponentTransform();
	const auto Back = SnapToAxis(PackTransform, -InCharacter.GetActorForwardVector());
	const auto Up = SnapToAxis(PackTransform, InCharacter.GetActorUpVector());
	const auto BodyBounds = Pack->GetSkeletalMeshAsset() ? Pack->GetSkeletalMeshAsset()->GetBounds() : FBoxSphereBounds(ForceInit);
	const auto Along = [&BodyBounds](const FVector& InAxis) { return FVector::DotProduct(BodyBounds.BoxExtent, InAxis.GetAbs()); };
	// Of half the pack: on its back, where the flap begins. Without a pack between the shoulders.
	const double BackShare = bPack ? 1.0 : 0.45;
	const double UpShare = bPack ? 0.42 : 0.5;
	const auto Spot = BodyBounds.Origin + Back * Along(Back) * BackShare + Up * Along(Up) * UpShare;
	const auto Turned = FRotationMatrix::MakeFromXZ(Back, Up).ToQuat() * FRotator(LeanDegrees, 0.0, CrookedDegrees).Quaternion();
	SetRelativeLocationAndRotation(Spot, Turned);
}

void UBackNoteComponent::Stick(ACharacter& InCharacter)
{
	using namespace BackNotePrivate;

	USkeletalMeshComponent* Pack = InCharacter.GetMesh();
	for (auto* Component : TInlineComponentArray<USkeletalMeshComponent*>(&InCharacter))
	{
		if (Component->GetFName() != TEXT("BackpackMesh") || !Component->GetSkeletalMeshAsset()) continue;
		Pack = Component;
	}
	SetupAttachment(Pack);
	SetUsingAbsoluteScale(true);
	Place(InCharacter);
	RegisterComponent();
	SettledAt = GetWorld()->GetTimeSeconds() + SettleSeconds;

	// X is out of the paper.
	constexpr double CubeSize = 100.0;
	auto* Paper = NewObject<UStaticMeshComponent>(&InCharacter);
	Paper->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Paper->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	Paper->SetCanEverAffectNavigation(false);
	Paper->SetupAttachment(this);
	Paper->SetRelativeScale3D(FVector(PaperDepth, PaperWidth, PaperHeight) / CubeSize);
	if (auto* ShapeMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
	{
		auto* Material = UMaterialInstanceDynamic::Create(ShapeMaterial, this);
		Material->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.85f, 0.81f, 0.68f));
		Paper->SetMaterial(0, Material);
	}
	Paper->RegisterComponent();

	const auto AddLine = [this, &InCharacter](const FText& InText, double InZ, double InRoll)
	{
		auto* Line = NewObject<UTextRenderComponent>(&InCharacter);
		Line->SetupAttachment(this);
		Line->SetRelativeLocationAndRotation(FVector(PaperDepth, 0.0, InZ), FRotator(0.0, 0.0, InRoll));
		Line->SetHorizontalAlignment(EHTA_Center);
		Line->SetVerticalAlignment(EVRTA_TextCenter);
		Line->SetWorldSize(LetterHeight);
		Line->SetTextRenderColor(FColor(28, 20, 26));
		Line->SetText(InText);
		Line->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		Line->RegisterComponent();
	};
	constexpr double FirstRoll = 3.0;
	constexpr double SecondRoll = -4.0;
	AddLine(LOCTEXT("Kick", "KICK"), LineOffset, FirstRoll);
	AddLine(LOCTEXT("Me", "ME"), -LineOffset, SecondRoll);
}

#undef LOCTEXT_NAMESPACE
