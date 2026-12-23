#include "MenuSign.h"

#include "FarmSaveSubsystem.h"
#include "MenuGameMode.h"
#include "Components/BoxComponent.h"
#include "Components/SplineMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

#define LOCTEXT_NAMESPACE "MainMenu"

DEFINE_LOG_CATEGORY_STATIC(LogMenuSign, Log, Log)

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

	// Where the sign's own meshes meet, as AssetTools/menu_sign/make_menu_sign.py builds them.
	constexpr float BeamUnderZ = 58.f;
	constexpr float RopeX = -4.8f;
	constexpr float TopRopeStartZ = 57.f;
	constexpr float TopKnotZ = 0.5f;
	// The hole in the bottom of a plank that the rope to the next one comes out of.
	constexpr float BottomHoleX = -3.f;
	constexpr float BottomHoleZ = -18.5f;
	constexpr float TopRopeSpread = 1.9f;
	// A slack rope bows outwards and a little towards the camera.
	constexpr float SlackTowardsCamera = 0.5f;

	// The letters take no scene light and shine with this share of their paint, so a toon post-process leaves
	// them alone and they read at night.
	constexpr float LetterGlow = 0.85f;
	// How much of a plank's tint its letters take: hover lifts them and a press dims them less than the wood.
	constexpr float LetterTintShare = 0.5f;
	// How bright the paint of a fully greyed plank's letters still is.
	constexpr float FadedLetterShade = 0.45f;
	// Ropes and knots take only part of a plank's tint: a pressed plank darkens more than its rope.
	constexpr float RopeTintShare = 0.5f;
	constexpr float RopeGreyShare = 0.4f;

#if !UE_BUILD_SHIPPING
	// So screenshots and tests can drive the sign without moving the user's mouse.
	constexpr int32 RealCursor = -2;
	TAutoConsoleVariable<int32> CVarMenuSignHover(TEXT("CFG.MenuSign.Hover"), RealCursor,
		TEXT("Stands in for the cursor on the menu signpost: a plank 0 to 3, -1 for none, -2 for the real mouse."));
	TAutoConsoleVariable<bool> CVarMenuSignHold(TEXT("CFG.MenuSign.Hold"), false,
		TEXT("Holds the button of the stand-in cursor down."));
#endif

	// The engine's basic shapes are 100 cm along every axis.
	constexpr float BasicShapeSize = 100.f;

	template <typename T>
	T* FindSignAsset(const TCHAR* InName)
	{
		const auto Path = FString::Printf(TEXT("/Game/ChillFarmGame/UI/MenuSign/%s.%s"), InName, InName);
		return ConstructorHelpers::FObjectFinderOptional<T>(*Path).Get();
	}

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
	// Hard references, so a cook takes the sign's art with the class: the menu needs it in its first frame.
	static auto* PostMesh = FindSignAsset<UStaticMesh>(TEXT("SM_SignPost"));
	static auto* BeamMesh = FindSignAsset<UStaticMesh>(TEXT("SM_SignBeam"));
	static auto* LoopMesh = FindSignAsset<UStaticMesh>(TEXT("SM_SignLoop"));
	static auto* RopeMesh = FindSignAsset<UStaticMesh>(TEXT("SM_SignRope"));
	static auto* KnotMesh = FindSignAsset<UStaticMesh>(TEXT("SM_SignKnot"));
	static UStaticMesh* const PlankMeshes[PlankCount] = {
		FindSignAsset<UStaticMesh>(TEXT("SM_SignPlank0")),
		FindSignAsset<UStaticMesh>(TEXT("SM_SignPlank1")),
		FindSignAsset<UStaticMesh>(TEXT("SM_SignPlank2")),
		FindSignAsset<UStaticMesh>(TEXT("SM_SignPlank3")),
	};
	static UStaticMesh* const LetterMeshes[PlankCount] = {
		FindSignAsset<UStaticMesh>(TEXT("SM_SignLabelContinue")),
		FindSignAsset<UStaticMesh>(TEXT("SM_SignLabelNewGame")),
		FindSignAsset<UStaticMesh>(TEXT("SM_SignLabelSettings")),
		FindSignAsset<UStaticMesh>(TEXT("SM_SignLabelQuit")),
	};
	static auto* Creak = FindSignAsset<USoundBase>(TEXT("S_SignCreak"));
	static auto* Knock = FindSignAsset<USoundBase>(TEXT("S_SignKnock"));
	static auto* Thud = FindSignAsset<USoundBase>(TEXT("S_SignThud"));
	CreakSound = Creak;
	KnockSound = Knock;
	ThudSound = Thud;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	const float PostHeight = BeamZ + BeamThickness * 0.5f - PostBottomZ;
	Post = PostMesh ? AddMesh(TEXT("Post"), PostMesh, RootComponent, FVector::ZeroVector)
		: AddShape(TEXT("Post"), Cylinder.Object, RootComponent, FVector(0.f, PostY, PostBottomZ + PostHeight * 0.5f),
			FVector(PostThickness, PostThickness, PostHeight));
	Beam = BeamMesh ? AddMesh(TEXT("Beam"), BeamMesh, RootComponent, FVector::ZeroVector)
		: AddShape(TEXT("Beam"), Cube.Object, RootComponent, FVector(0.f, (PostY + BeamEndY) * 0.5f, BeamZ),
			FVector(BeamThickness, BeamEndY - PostY, BeamThickness));
	for (const auto Side : { -1.f, 1.f })
	{
		Loops.Add(AddMesh(*FString::Printf(TEXT("Loop%d"), Loops.Num()), LoopMesh, RootComponent,
			FVector(0.f, Side * RopeY, BeamUnderZ)));
	}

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

		const FName PlankName = *FString::Printf(TEXT("Plank%d"), Index);
		Planks.Add(PlankMeshes[Index] ? AddMesh(PlankName, PlankMeshes[Index], Pivot, FVector::ZeroVector)
			: AddShape(PlankName, Cube.Object, Pivot, FVector(0.f, 0.f, -PlankHeight * 0.5f),
				FVector(PlankThickness, PlankWidth, PlankHeight)));

		Letters.Add(AddMesh(*FString::Printf(TEXT("Letters%d"), Index), LetterMeshes[Index], Pivot, FVector::ZeroVector));

		// Text faces the component's +X, so it is turned towards the camera.
		auto* Label = CreateDefaultSubobject<UTextRenderComponent>(*FString::Printf(TEXT("Label%d"), Index));
		Label->SetupAttachment(Pivot);
		Label->SetRelativeLocationAndRotation(FVector(-PlankThickness * 0.5f - 1.f, 0.f, -PlankHeight * 0.5f),
			FRotator(0.f, 180.f, 0.f));
		Label->SetHorizontalAlignment(EHTA_Center);
		Label->SetVerticalAlignment(EVRTA_TextCenter);
		Label->SetWorldSize(LabelSize);
		Label->SetText(Names[Index]);
		Label->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Label->SetVisibility(!LetterMeshes[Index]);
		Labels.Add(Label);

		auto* HitBox = CreateDefaultSubobject<UBoxComponent>(*FString::Printf(TEXT("HitBox%d"), Index));
		HitBox->SetupAttachment(RootComponent);
		HitBox->SetRelativeLocation(FVector(0.f, 0.f, TopZ - PlankHeight * 0.5f));
		HitBox->SetBoxExtent(FVector(PlankThickness, PlankWidth, PlankHeight) * 0.5f);
		HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
		HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
		HitBoxes.Add(HitBox);

		for (const auto Side : { -1.f, 1.f })
		{
			auto* Knot = AddMesh(*FString::Printf(TEXT("Knot%d"), Knots.Num()), KnotMesh, Pivot,
				FVector(RopeX, Side * RopeY, TopKnotZ));
			Knots.Add(Knot);
			KnotPlanks.Add(Index);

			const int32 Strands = Index == 0 && RopeMesh ? 2 : 1;
			for (int32 Strand = 0; Strand < Strands; ++Strand)
			{
				auto* Rope = CreateDefaultSubobject<USplineMeshComponent>(*FString::Printf(TEXT("Rope%d"), Ropes.Num()));
				Rope->SetupAttachment(RootComponent);
				Rope->SetMobility(EComponentMobility::Movable);
				Rope->SetStaticMesh(RopeMesh ? RopeMesh : Cylinder.Object.Get());
				Rope->SetForwardAxis(ESplineMeshAxis::Z, false);
				// Ropes hang along Z, so the default up direction would not do.
				Rope->SetSplineUpDir(FVector::ForwardVector, false);
				Rope->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				if (!RopeMesh)
				{
					Rope->SetStartScale(FVector2D(RopeThickness / BasicShapeSize), false);
					Rope->SetEndScale(FVector2D(RopeThickness / BasicShapeSize), false);
				}
				Ropes.Add(Rope);
				RopePlanks.Add(Index);
				RopeSides.Add(Side);
				RopeSpreads.Add(Strands == 1 ? 0.f : (Strand == 0 ? -TopRopeSpread : TopRopeSpread));
			}
		}
	}

	OwnSprings.SetNum(PlankCount);
	CarriedSprings.SetNum(PlankCount);
	States.Init(MenuPlankRules::EPlankState::Normal, PlankCount);
	Looks.SetNum(PlankCount);
}

UStaticMeshComponent* AMenuSign::AddMesh(FName InName, UStaticMesh* InMesh, USceneComponent* InParent,
	const FVector& InLocation)
{
	auto* Shape = CreateDefaultSubobject<UStaticMeshComponent>(InName);
	Shape->SetupAttachment(InParent);
	Shape->SetStaticMesh(InMesh);
	Shape->SetRelativeLocation(InLocation);
	Shape->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	return Shape;
}

UStaticMeshComponent* AMenuSign::AddShape(FName InName, UStaticMesh* InMesh, USceneComponent* InParent,
	const FVector& InLocation, const FVector& InSize)
{
	auto* Shape = AddMesh(InName, InMesh, InParent, InLocation);
	Shape->SetRelativeScale3D(InSize / BasicShapeSize);
	return Shape;
}

void AMenuSign::BeginPlay()
{
	Super::BeginPlay();

	// SetColor only reaches the basic shapes and PaintMesh only the sign's own meshes, so each part gets its own.
	const auto IsShape = [](const UStaticMeshComponent& InShape)
	{
		return InShape.GetStaticMesh() && InShape.GetStaticMesh()->GetPathName().StartsWith(TEXT("/Engine/"));
	};
	if (IsShape(*Post)) SetColor(*Post, PostColor);
	if (IsShape(*Beam)) SetColor(*Beam, PostColor);
	for (const auto& Rope : Ropes) if (IsShape(*Rope)) SetColor(*Rope, RopeColor);

	for (int32 Index = 0; Index < Planks.Num(); ++Index)
	{
		const bool bEnabled = CanEnablePlank(Index);
		EnabledPlanks.Add(bEnabled);
		if (IsShape(*Planks[Index])) SetColor(*Planks[Index], bEnabled ? PlankColor : DisabledPlankColor);
		Labels[Index]->SetTextRenderColor(bEnabled ? LabelColor : DisabledLabelColor);

		// A disabled plank is grey from the first frame.
		Looks[Index] = MenuPlankRules::GetTargetLook(MenuPlankRules::GetState(bEnabled, false, false));
		ApplyLook(Index);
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

	const auto Cursor = ReadCursor(*Controller);
	if (Cursor.bPressedNow) PressedPlank = Cursor.Hovered;

	TArray<MenuPlankRules::FPlankPose> OwnPoses;
	for (int32 Index = 0; Index < OwnSprings.Num(); ++Index)
	{
		const auto State = MenuPlankRules::GetState(IsPlankEnabled(Index), Index == Cursor.Hovered,
			Cursor.bHeld && Index == PressedPlank);
		const auto SinceCreak = static_cast<float>(GetWorld()->GetRealTimeSeconds() - LastCreakTime);
		Play(MenuPlankRules::GetSound(States[Index], State, Cursor.bPressedNow && Index == Cursor.Hovered, SinceCreak));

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

		const auto Look = MenuPlankRules::FadeLook(Looks[Index], MenuPlankRules::GetTargetLook(State), DeltaSeconds);
		if (Look == Looks[Index]) continue;

		Looks[Index] = Look;
		ApplyLook(Index);
	}
	ApplyPoses(MenuPlankRules::StepLadder(OwnPoses, CarriedSprings, DeltaSeconds));

	if (Cursor.bReleasedNow)
	{
		const bool bActivate = MenuPlankRules::ShouldActivate(PressedPlank, Cursor.Hovered, IsPlankEnabled(Cursor.Hovered));
		PressedPlank = INDEX_NONE;
		if (bActivate) Activate(Cursor.Hovered);
	}
}

AMenuSign::FCursor AMenuSign::ReadCursor(const APlayerController& InController)
{
#if !UE_BUILD_SHIPPING
	if (const auto Forced = CVarMenuSignHover.GetValueOnGameThread(); Forced != RealCursor)
	{
		const auto bHeld = CVarMenuSignHold.GetValueOnGameThread();
		const FCursor Cursor{ Forced, bHeld && !bWasHeld, bHeld, !bHeld && bWasHeld };
		bWasHeld = bHeld;
		return Cursor;
	}
#endif

	return { GetHoveredPlank(InController), InController.WasInputKeyJustPressed(EKeys::LeftMouseButton),
		InController.IsInputKeyDown(EKeys::LeftMouseButton),
		InController.WasInputKeyJustReleased(EKeys::LeftMouseButton) };
}

void AMenuSign::Play(MenuPlankRules::EPlankSound InSound)
{
	USoundBase* Sound = nullptr;
	switch (InSound)
	{
	case MenuPlankRules::EPlankSound::Creak:
		Sound = CreakSound;
		LastCreakTime = GetWorld()->GetRealTimeSeconds();
		break;
	case MenuPlankRules::EPlankSound::Knock: Sound = KnockSound; break;
	case MenuPlankRules::EPlankSound::Thud: Sound = ThudSound; break;
	default: return;
	}
	if (!Sound) return;

	const auto Pitch = MenuPlankRules::GetSoundPitch(FMath::FRandRange(-1.f, 1.f));
	UE_LOG(LogMenuSign, Log, TEXT("Sound %s at pitch %.2f"), *Sound->GetName(), Pitch);
	// Persists across the level change, so a click that leaves the menu is still heard.
	UGameplayStatics::SpawnSound2D(this, Sound, 1.f, Pitch, 0.f, nullptr, true);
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
			FRotator(Looks[Index].Pitch, 0.f, Pose.Roll));
	}

	for (int32 Index = 0; Index < Ropes.Num(); ++Index)
	{
		const int32 Plank = RopePlanks[Index];
		const float Side = RopeSides[Index];
		const float Y = Side * RopeY;

		// The top plank hangs from the beam, every other one from the holes in the bottom of the plank above.
		const FVector From = Plank == 0
			? FVector(RopeX, Y + RopeSpreads[Index], TopRopeStartZ)
			: Pivots[Plank - 1]->GetRelativeTransform().TransformPosition(FVector(BottomHoleX, Y, BottomHoleZ));
		const FVector To = Pivots[Plank]->GetRelativeTransform().TransformPosition(FVector(RopeX, Y, TopKnotZ));

		const auto Tangents = MenuPlankRules::GetRopeTangents(From, To, FVector(-SlackTowardsCamera, Side, 0.f),
			Looks[Plank].Slack);
		Ropes[Index]->SetStartAndEnd(From, Tangents.Start, To, Tangents.End);
	}
}

void AMenuSign::ApplyLook(int32 InIndex)
{
	const auto& Look = Looks[InIndex];
	PaintMesh(*Planks[InIndex], Look.Tint, Look.Grey, Look.Glow);
	// Old paint fades along with its wood.
	const auto LetterTint = FMath::Lerp(FLinearColor::White, Look.Tint, LetterTintShare)
		* FMath::Lerp(1.f, FadedLetterShade, Look.Grey);
	PaintMesh(*Letters[InIndex], LetterTint, Look.Grey, LetterGlow, 1.f);

	const auto RopeTint = FMath::Lerp(FLinearColor::White, Look.Tint, RopeTintShare);
	const auto RopeGrey = Look.Grey * RopeGreyShare;
	for (int32 Index = 0; Index < Knots.Num(); ++Index)
	{
		if (KnotPlanks[Index] == InIndex) PaintMesh(*Knots[Index], RopeTint, RopeGrey, Look.Glow);
	}
	for (int32 Index = 0; Index < Ropes.Num(); ++Index)
	{
		if (RopePlanks[Index] == InIndex) PaintMesh(*Ropes[Index], RopeTint, RopeGrey, Look.Glow);
	}
	if (InIndex != 0) return;

	for (const auto& Loop : Loops) PaintMesh(*Loop, RopeTint, RopeGrey, 0.f);
}

void AMenuSign::PaintMesh(UPrimitiveComponent& InMesh, const FLinearColor& InTint, float InGrey, float InGlow,
	float InUnlit) const
{
	auto* Material = Cast<UMaterialInstanceDynamic>(InMesh.GetMaterial(0));
	if (!Material)
	{
		const auto* Parent = InMesh.GetMaterial(0);
		if (!Parent || Parent->GetName() != TEXT("M_MenuSign")) return;

		Material = InMesh.CreateAndSetMaterialInstanceDynamic(0);
	}
	Material->SetVectorParameterValue(TEXT("Tint"), InTint);
	Material->SetVectorParameterValue(TEXT("Look"), FLinearColor(InGrey, InGlow, InUnlit));
}

void AMenuSign::SetColor(UStaticMeshComponent& InShape, const FLinearColor& InColor) const
{
	if (auto* Material = InShape.CreateAndSetMaterialInstanceDynamic(0))
	{
		Material->SetVectorParameterValue(TEXT("Color"), InColor);
	}
}

#undef LOCTEXT_NAMESPACE
