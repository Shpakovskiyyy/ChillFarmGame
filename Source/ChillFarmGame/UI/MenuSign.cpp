#include "MenuSign.h"

#include "FarmSaveSubsystem.h"
#include "MenuGameMode.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

#define LOCTEXT_NAMESPACE "MainMenu"

namespace
{
	// The planks, top to bottom.
	constexpr int32 ContinuePlank = 0;
	constexpr int32 NewGamePlank = 1;
	constexpr int32 SettingsPlank = 2;
	constexpr int32 QuitPlank = 3;
	constexpr int32 PlankCount = 4;

	// Sizes and places in centimetres, relative to the middle of the plank column.
	constexpr float PlankWidth = 100.f;
	constexpr float PlankHeight = 24.f;
	constexpr float PlankThickness = 6.f;
	constexpr float TopPlankZ = 44.f;
	constexpr float PlankStep = 34.f;
	constexpr float BeamZ = 62.f;
	constexpr float BeamThickness = 8.f;
	constexpr float BeamEndY = 52.f;
	constexpr float PostY = -68.f;
	constexpr float PostThickness = 10.f;
	constexpr float PostBottomZ = -100.f;
	constexpr float RopeY = 38.f;
	constexpr float RopeThickness = 1.6f;
	constexpr float LabelSize = 13.f;

	// The engine's basic shapes are 100 cm along every axis.
	constexpr float BasicShapeSize = 100.f;

	constexpr float SignTopZ = BeamZ + BeamThickness * 0.5f;
	constexpr float SignBottomZ = TopPlankZ - PlankStep * (PlankCount - 1) - PlankHeight;
}

float AMenuSign::GetHeight()
{
	return SignTopZ - SignBottomZ;
}

float AMenuSign::GetMiddleHeight()
{
	return (SignTopZ + SignBottomZ) * 0.5f;
}

AMenuSign::AMenuSign()
{
	PrimaryActorTick.bCanEverTick = true;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	const float PostHeight = BeamZ + BeamThickness * 0.5f - PostBottomZ;
	Post = AddShape(TEXT("Post"), Cylinder.Object, RootComponent, FVector(0.f, PostY, PostBottomZ + PostHeight * 0.5f),
		FVector(PostThickness, PostThickness, PostHeight));
	Beam = AddShape(TEXT("Beam"), Cube.Object, RootComponent, FVector(0.f, (PostY + BeamEndY) * 0.5f, BeamZ),
		FVector(BeamThickness, BeamEndY - PostY, BeamThickness));

	const FText Names[PlankCount] = {
		LOCTEXT("Continue", "Continue"),
		LOCTEXT("NewGame", "New Game"),
		LOCTEXT("Settings", "Settings"),
		LOCTEXT("Quit", "Quit"),
	};

	for (int32 Index = 0; Index < PlankCount; ++Index)
	{
		const float TopZ = TopPlankZ - PlankStep * Index;

		auto* Pivot = CreateDefaultSubobject<USceneComponent>(*FString::Printf(TEXT("Pivot%d"), Index));
		Pivot->SetupAttachment(RootComponent);
		Pivot->SetRelativeLocation(FVector(0.f, 0.f, TopZ));
		Pivots.Add(Pivot);

		Planks.Add(AddShape(*FString::Printf(TEXT("Plank%d"), Index), Cube.Object, Pivot,
			FVector(0.f, 0.f, -PlankHeight * 0.5f), FVector(PlankThickness, PlankWidth, PlankHeight)));

		// Text faces the component's +X, so it is turned towards the camera.
		auto* Label = CreateDefaultSubobject<UTextRenderComponent>(*FString::Printf(TEXT("Label%d"), Index));
		Label->SetupAttachment(Pivot);
		Label->SetRelativeLocationAndRotation(FVector(-PlankThickness * 0.5f - 0.5f, 0.f, -PlankHeight * 0.5f),
			FRotator(0.f, 180.f, 0.f));
		Label->SetHorizontalAlignment(EHTA_Center);
		Label->SetVerticalAlignment(EVRTA_TextCenter);
		Label->SetWorldSize(LabelSize);
		Label->SetText(Names[Index]);
		Label->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Labels.Add(Label);

		auto* HitBox = CreateDefaultSubobject<UBoxComponent>(*FString::Printf(TEXT("HitBox%d"), Index));
		HitBox->SetupAttachment(RootComponent);
		HitBox->SetRelativeLocation(FVector(0.f, 0.f, TopZ - PlankHeight * 0.5f));
		HitBox->SetBoxExtent(FVector(PlankThickness, PlankWidth, PlankHeight) * 0.5f);
		HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
		HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
		HitBoxes.Add(HitBox);

		for (const TCHAR* Side : { TEXT("Left"), TEXT("Right") })
		{
			Ropes.Add(AddShape(*FString::Printf(TEXT("Rope%s%d"), Side, Index), Cylinder.Object, RootComponent,
				FVector::ZeroVector, FVector(RopeThickness)));
		}
	}

	OwnSprings.SetNum(PlankCount);
	CarriedSprings.SetNum(PlankCount);
	States.Init(MenuPlankRules::EPlankState::Normal, PlankCount);
}

UStaticMeshComponent* AMenuSign::AddShape(FName InName, UStaticMesh* InMesh, USceneComponent* InParent,
	const FVector& InLocation, const FVector& InSize)
{
	auto* Shape = CreateDefaultSubobject<UStaticMeshComponent>(InName);
	Shape->SetupAttachment(InParent);
	Shape->SetStaticMesh(InMesh);
	Shape->SetRelativeLocation(InLocation);
	Shape->SetRelativeScale3D(InSize / BasicShapeSize);
	Shape->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	return Shape;
}

void AMenuSign::BeginPlay()
{
	Super::BeginPlay();

	SetColor(*Post, PostColor);
	SetColor(*Beam, PostColor);
	for (const auto& Rope : Ropes) SetColor(*Rope, RopeColor);

	for (int32 Index = 0; Index < Planks.Num(); ++Index)
	{
		const bool bEnabled = CanEnablePlank(Index);
		EnabledPlanks.Add(bEnabled);
		SetColor(*Planks[Index], bEnabled ? PlankColor : DisabledPlankColor);
		Labels[Index]->SetTextRenderColor(bEnabled ? LabelColor : DisabledLabelColor);
	}

	TArray<MenuPlankRules::FPlankPose> RestPoses;
	RestPoses.SetNum(Planks.Num());
	ApplyPoses(RestPoses);
}

void AMenuSign::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const auto* Controller = Cast<APlayerController>(GetOwner());
	if (!Controller) return;

	const int32 Hovered = GetHoveredPlank(*Controller);
	if (Controller->WasInputKeyJustPressed(EKeys::LeftMouseButton)) PressedPlank = Hovered;
	const bool bHeld = Controller->IsInputKeyDown(EKeys::LeftMouseButton);

	TArray<MenuPlankRules::FPlankPose> OwnPoses;
	for (int32 Index = 0; Index < OwnSprings.Num(); ++Index)
	{
		const auto State = MenuPlankRules::GetState(IsPlankEnabled(Index), Index == Hovered, bHeld && Index == PressedPlank);
		auto& Spring = OwnSprings[Index];
		if (State != States[Index])
		{
			const MenuPlankRules::FKickRandom Random{ FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f), FMath::FRand() };
			const auto Kick = MenuPlankRules::GetKick(States[Index], State, Random);
			Spring.Velocity.Roll += Kick.Roll;
			Spring.Velocity.Push += Kick.Push;
			States[Index] = State;
		}
		Spring = MenuPlankRules::Swing(Spring, MenuPlankRules::GetTargetPose(State), DeltaSeconds);
		OwnPoses.Add(Spring.Pose);
	}
	ApplyPoses(MenuPlankRules::StepLadder(OwnPoses, CarriedSprings, DeltaSeconds));

	if (Controller->WasInputKeyJustReleased(EKeys::LeftMouseButton))
	{
		const bool bActivate = MenuPlankRules::ShouldActivate(PressedPlank, Hovered, IsPlankEnabled(Hovered));
		PressedPlank = INDEX_NONE;
		if (bActivate) Activate(Hovered);
	}
}

int32 AMenuSign::GetHoveredPlank(const APlayerController& InController) const
{
	FHitResult Hit;
	if (!InController.GetHitResultUnderCursor(ECC_Visibility, false, Hit)) return INDEX_NONE;

	return HitBoxes.IndexOfByKey(Hit.GetComponent());
}

bool AMenuSign::IsPlankEnabled(int32 InIndex) const
{
	return EnabledPlanks.IsValidIndex(InIndex) && EnabledPlanks[InIndex];
}

bool AMenuSign::CanEnablePlank(int32 InIndex) const
{
	switch (InIndex)
	{
	case ContinuePlank: return UGameplayStatics::DoesSaveGameExist(UFarmSaveSubsystem::DefaultSlot, 0);
	case NewGamePlank:
	case QuitPlank: return true;
	// Settings waits for its own screen.
	case SettingsPlank:
	default: return false;
	}
}

void AMenuSign::Activate(int32 InIndex)
{
	const auto* Mode = Cast<AMenuGameMode>(UGameplayStatics::GetGameMode(this));
	if (!ensureMsgf(Mode, TEXT("The main menu needs the menu game mode"))) return;

	switch (InIndex)
	{
	// The game mode loads the saved farm by itself when the game map starts.
	case ContinuePlank: Mode->OpenGame(FString()); break;
	case NewGamePlank: Mode->OpenGame(TEXT("NewGame=1")); break;
	case QuitPlank: Mode->QuitGame(Cast<APlayerController>(GetOwner())); break;
	default: break;
	}
}

void AMenuSign::ApplyPoses(TConstArrayView<MenuPlankRules::FPlankPose> InPoses)
{
	for (int32 Index = 0; Index < Pivots.Num(); ++Index)
	{
		const auto& Pose = InPoses[Index];
		const float TopZ = TopPlankZ - PlankStep * Index;
		Pivots[Index]->SetRelativeLocationAndRotation(FVector(Pose.Push, 0.f, TopZ - Pose.Drop),
			FRotator(0.f, 0.f, Pose.Roll));
	}

	for (int32 Index = 0; Index < Ropes.Num(); ++Index)
	{
		const int32 Plank = Index / 2;
		const float Y = Index % 2 == 0 ? -RopeY : RopeY;

		// The top plank hangs from the beam, every other one from the bottom of the plank above.
		const FVector From = Plank == 0
			? FVector(0.f, Y, BeamZ - BeamThickness * 0.5f)
			: Pivots[Plank - 1]->GetRelativeTransform().TransformPosition(FVector(0.f, Y, -PlankHeight));
		const FVector To = Pivots[Plank]->GetRelativeTransform().TransformPosition(FVector(0.f, Y, 0.f));

		Ropes[Index]->SetRelativeLocationAndRotation((From + To) * 0.5f, FRotationMatrix::MakeFromZ(To - From).Rotator());
		Ropes[Index]->SetRelativeScale3D(FVector(RopeThickness, RopeThickness, FVector::Distance(From, To)) / BasicShapeSize);
	}
}

void AMenuSign::SetColor(UStaticMeshComponent& InShape, const FLinearColor& InColor) const
{
	if (auto* Material = InShape.CreateAndSetMaterialInstanceDynamic(0))
	{
		Material->SetVectorParameterValue(TEXT("Color"), InColor);
	}
}

#undef LOCTEXT_NAMESPACE
