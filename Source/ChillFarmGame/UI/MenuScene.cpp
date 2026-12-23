#include "MenuScene.h"

#include "MenuSceneRules.h"
#include "Animation/AnimationAsset.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

int32 AMenuScene::LastShownIndex = INDEX_NONE;

AMenuScene::AMenuScene()
{
	PrimaryActorTick.bCanEverTick = false;

	auto* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(Root);
	Camera->SetRelativeLocation(FVector(-400.0, 0.0, 120.0));
	Camera->FieldOfView = 40.f;

	Farmer = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Farmer"));
	Farmer->SetupAttachment(Root);
	Farmer->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	Farmer->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

AMenuScene* AMenuScene::ShowRandom(const UObject* InWorldContext, APlayerController* InController)
{
	TArray<AActor*> Found;
	UGameplayStatics::GetAllActorsOfClass(InWorldContext, AMenuScene::StaticClass(), Found);
	if (Found.IsEmpty()) return nullptr;

	// Actor order is not stable between runs of the level; the name is.
	Found.Sort([](const AActor& A, const AActor& B) { return A.GetName() < B.GetName(); });

	const auto Ticks = FDateTime::UtcNow().GetTicks();
	const auto Seed = static_cast<int32>(Ticks ^ (Ticks >> 32));
	const auto Index = MenuSceneRules::PickScene(Found.Num(), Seed, LastShownIndex);
	LastShownIndex = Index;

	AMenuScene* Shown = nullptr;
	for (auto i = 0; i < Found.Num(); ++i)
	{
		auto* Scene = CastChecked<AMenuScene>(Found[i]);
		Scene->SetShown(i == Index);
		if (i == Index) Shown = Scene;
	}

	if (Shown && InController) InController->SetViewTarget(Shown);
	return Shown;
}

void AMenuScene::HideAll(const UObject* InWorldContext)
{
	TArray<AActor*> Found;
	UGameplayStatics::GetAllActorsOfClass(InWorldContext, AMenuScene::StaticClass(), Found);
	for (auto* Actor : Found) CastChecked<AMenuScene>(Actor)->SetShown(false);
}

void AMenuScene::SetUp(USkeletalMesh* InMesh, UAnimationAsset* InAnimation, double InFarmerYaw, const FTransform& InCamera)
{
	Farmer->SetSkeletalMeshAsset(InMesh);
	Farmer->SetRelativeRotation(FRotator(0.0, InFarmerYaw, 0.0));
	FarmerAnimation = InAnimation;
	Camera->SetRelativeTransform(InCamera);
}

UStaticMeshComponent* AMenuScene::GiveTool(UStaticMesh* InMesh, FName InBone, const FTransform& InHold)
{
	if (!InMesh) return nullptr;

	auto* Tool = NewObject<UStaticMeshComponent>(this);
	Tool->SetStaticMesh(InMesh);
	Tool->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Tool->SetupAttachment(Farmer, InBone);
	Tool->SetRelativeTransform(InHold);
	Tool->RegisterComponent();
	return Tool;
}

void AMenuScene::SetShown(bool bInShown)
{
	SetActorHiddenInGame(!bInShown);

	TArray<AActor*> Attached;
	GetAttachedActors(Attached, true, true);
	for (auto* Actor : Attached) Actor->SetActorHiddenInGame(!bInShown);

	if (!bInShown)
	{
		Farmer->Stop();
		return;
	}
	if (FarmerAnimation) Farmer->PlayAnimation(FarmerAnimation, true);
}
