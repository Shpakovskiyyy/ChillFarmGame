#include "ChillFarmGameCharacter.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "BackpackAnimInstance.h"
#include "Camera/CameraComponent.h"
#include "CFGCollision.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "FarmerAnimInstance.h"
#include "FarmerAttributeSet.h"
#include "FarmerBodyComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HeldToolComponent.h"
#include "HAL/IConsoleManager.h"
#include "NavigationInvokerComponent.h"
#include "UObject/ConstructorHelpers.h"

#include "Materials/Material.h"

DEFINE_LOG_CATEGORY_STATIC(LogCFGCharacter, Log, All)


static const auto s_CharacterCapsuleSize = FVector2D(42.f, 96.0f);

// Snappy, cartoon starts, stops and turns: full speed in a quarter of a second, a stop in a fifth.
static const auto s_CharacterMovementRotationRate = FRotator(0.f, 900.f, 0.f);
static constexpr auto s_MaxAcceleration = 2400.f;
static constexpr auto s_BrakingDecelerationWalking = 3000.f;

static const TCHAR* s_StylizedAnimClassPath = TEXT("/Game/ChillFarmGame/Characters/Farmer/Animations/Stylized/ABP_Farmer_Stylized");
static const TCHAR* s_ClassicAnimClassPath = TEXT("/Game/ChillFarmGame/Characters/Farmer/Animations/ABP_Farmer");

static const FName s_BackpackSocketName(TEXT("BackpackSocket"));
static const TCHAR* s_StraplessPackPath = TEXT("/Game/ChillFarmGame/Characters/Backpack/SK_Backpack_Strapless.SK_Backpack_Strapless");


AChillFarmGameCharacter::AChillFarmGameCharacter()
{
	GetCapsuleComponent()->InitCapsuleSize( s_CharacterCapsuleSize.X, s_CharacterCapsuleSize.Y );

	// Don't rotate character to camera direction
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	auto CharacterMovementComp = GetCharacterMovement();
	CharacterMovementComp->bOrientRotationToMovement = true; // Rotate character to moving direction
	CharacterMovementComp->RotationRate = s_CharacterMovementRotationRate;
	CharacterMovementComp->MaxAcceleration = s_MaxAcceleration;
	CharacterMovementComp->BrakingDecelerationWalking = s_BrakingDecelerationWalking;
	CharacterMovementComp->bConstrainToPlane = true;
	CharacterMovementComp->bSnapToPlaneAtStart = true;

	// Leave room for a nav tile and the farmer's movement inside the streamed ground (8000 cm).
	constexpr float NavGenerationRadiusCm = 4000.f;
	constexpr float NavRemovalRadiusCm = 6000.f;
	NavigationInvoker = CreateDefaultSubobject<UNavigationInvokerComponent>(TEXT("NavigationInvoker"));
	NavigationInvoker->SetGenerationRadii(NavGenerationRadiusCm, NavRemovalRadiusCm);

	// The arm keeps its own world rotation: the farmer turns to walk, the camera does not swing with it.
	// Its pitch, yaw and length come from the camera rig every frame (ApplyCameraRig).
	SpringArm = CreateDefaultSubobject<USpringArmComponent>( TEXT("SpringArm") );
	SpringArm->SetupAttachment( RootComponent );
	SpringArm->SetUsingAbsoluteRotation(true);
	SpringArm->bEnableCameraLag = true;
	SpringArm->bEnableCameraRotationLag = false; // the rig eases the yaw itself
	constexpr float FarmingCameraLagSpeedPerSecond = 6.f;
	constexpr float FarmingCameraMaxLagDistanceCm = 400.f;
	SpringArm->CameraLagSpeed = FarmingCameraLagSpeedPerSecond;
	SpringArm->CameraLagMaxDistance = FarmingCameraMaxLagDistanceCm;
	const auto Start = CameraRigRules::PoseForDistance(CameraRig.StartDistance, CameraRig);
	SpringArm->TargetArmLength = Start.ArmLength;
	SpringArm->SetRelativeRotation(FRotator(Start.Pitch, CameraRig.StartYaw, 0.f));
	SpringArm->bDoCollisionTest = false;

	CameraComponent = CreateDefaultSubobject<UCameraComponent>( TEXT("CameraComponent") );
	CameraComponent->SetupAttachment( SpringArm, USpringArmComponent::SocketName );
	CameraComponent->bUsePawnControlRotation = false; // Camera does not rotate relative to arm
	CameraComponent->SetFieldOfView(Start.FieldOfView);

	// The socket's offset puts the mesh's origin where the pack sits on the back, so no relative transform here.
	BackpackMesh = CreateDefaultSubobject<USkeletalMeshComponent>( TEXT("BackpackMesh") );
	BackpackMesh->SetupAttachment( GetMesh(), s_BackpackSocketName );
	BackpackMesh->SetCollisionEnabled( ECollisionEnabled::NoCollision );
	BackpackMesh->SetGenerateOverlapEvents( false );

	FarmerBody = CreateDefaultSubobject<UFarmerBodyComponent>( TEXT("FarmerBody") );
	Look = FarmerLooks::Of( FarmerLooks::YoungFarmer );

	HeldTool = CreateDefaultSubobject<UHeldToolComponent>( TEXT("HeldTool") );
	HeldTool->SetupAttachment( GetMesh() );

	static ConstructorHelpers::FClassFinder<UAnimInstance> StylizedAnimBPClass(s_StylizedAnimClassPath);
	StylizedAnimClass = StylizedAnimBPClass.Class;
	static ConstructorHelpers::FClassFinder<UAnimInstance> ClassicAnimBPClass(s_ClassicAnimClassPath);
	ClassicAnimClass = ClassicAnimBPClass.Class;

	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
}

void AChillFarmGameCharacter::BeginPlay()
{
	Super::BeginPlay();

	// Again here, in case BP_CFG_Character saved the arm from before it kept its own rotation.
	SpringArm->SetUsingAbsoluteRotation(true);
	SpringArm->bEnableCameraRotationLag = false;
	FarmingLagSpeed = SpringArm->CameraLagSpeed;
	// The arm sweeps from the raised pivot to the offset socket, including any follow lag.
	constexpr float ShoulderCameraProbeRadiusCm = 24.f;
	SpringArm->ProbeChannel = CFGCollision::Ground;
	SpringArm->ProbeSize = ShoulderCameraProbeRadiusCm;

	TargetDistance = CurrentDistance = CameraRigRules::StepZoom(CameraRig.StartDistance, 0.f, CameraRig);
	TargetYaw = CurrentYaw = FRotator::NormalizeAxis(CameraRig.StartYaw);
	ApplyCameraRig();

	// Over the meshes BP_CFG_Character saved.
	OwnPack = BackpackMesh->GetSkeletalMeshAsset();
	ApplyLook( Look );
	SetAnimStyle( AnimStyle );
}

void AChillFarmGameCharacter::ApplyLook(const FFarmerLook& InLook)
{
	WearUnchecked( FarmerLooks::Resolve(InLook) );
}

void AChillFarmGameCharacter::WearUnchecked(const FFarmerLook& InLook)
{
	if ( !FarmerBody->Wear(InLook) )
	{
		UE_LOG(LogCFGCharacter, Warning, TEXT("'%s' has no torso for the look of %s"), *GetNameSafe(this), *InLook.Torso.ToString());
		return;
	}
	Look = InLook;
	HandleBodyChanged();
}

void AChillFarmGameCharacter::ShowOriginalFarmer()
{
	FarmerBody->WearOriginal();
	HandleBodyChanged();
}

void AChillFarmGameCharacter::HandleBodyChanged()
{
	// Straps of its own carry the pack, so it goes without its folded loops.
	auto* Pack = FarmerBody->HasStraps() ? LoadObject<USkeletalMesh>( nullptr, s_StraplessPackPath ) : OwnPack.Get();
	if ( Pack && BackpackMesh->GetSkeletalMeshAsset() != Pack ) BackpackMesh->SetSkeletalMeshAsset( Pack );
	BackpackMesh->AttachToComponent( GetMesh(), FAttachmentTransformRules::KeepRelativeTransform, s_BackpackSocketName );
	// A body without the socket would wear the pack at its feet.
	BackpackMesh->SetVisibility( GetMesh()->DoesSocketExist(s_BackpackSocketName) );
	HeldTool->Refresh();
}

UAbilitySystemComponent* AChillFarmGameCharacter::GetAbilitySystemComponent() const
{
	return UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetController());
}

void AChillFarmGameCharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);

	if (BaseWalkSpeed <= 0.f) BaseWalkSpeed = GetCharacterMovement()->MaxWalkSpeed;

	auto* AbilitySystem = GetAbilitySystemComponent();
	if (!AbilitySystem) return;

	const auto Attribute = UFarmerAttributeSet::GetMoveSpeedMultiplierAttribute();
	AbilitySystem->GetGameplayAttributeValueChangeDelegate(Attribute).AddUObject(this, &AChillFarmGameCharacter::HandleMoveSpeedChanged);
	if (AbilitySystem->HasAttributeSetForAttribute(Attribute)) ApplyMoveSpeed(AbilitySystem->GetNumericAttribute(Attribute));
}

void AChillFarmGameCharacter::UnPossessed()
{
	// Before the controller is gone.
	if (auto* AbilitySystem = GetAbilitySystemComponent())
	{
		AbilitySystem->GetGameplayAttributeValueChangeDelegate(UFarmerAttributeSet::GetMoveSpeedMultiplierAttribute()).RemoveAll(this);
	}
	Super::UnPossessed();
}

void AChillFarmGameCharacter::HandleMoveSpeedChanged(const FOnAttributeChangeData& InChange)
{
	ApplyMoveSpeed(InChange.NewValue);
}

void AChillFarmGameCharacter::ApplyMoveSpeed(float InMultiplier)
{
	GetCharacterMovement()->MaxWalkSpeed = BaseWalkSpeed * InMultiplier;
}

void AChillFarmGameCharacter::SetAnimStyle(EFarmerAnimStyle InStyle)
{
	AnimStyle = InStyle;

	const TSubclassOf<UAnimInstance> AnimClass = InStyle == EFarmerAnimStyle::Stylized ? StylizedAnimClass : ClassicAnimClass;
	if ( !AnimClass )
	{
		UE_LOG(LogCFGCharacter, Warning, TEXT("'%s' has no anim class for style %s"), *GetNameSafe(this), *UEnum::GetValueAsString(InStyle));
		return;
	}
	if ( GetMesh()->GetAnimClass() != AnimClass ) GetMesh()->SetAnimInstanceClass( AnimClass );
}

void AChillFarmGameCharacter::PlayFarmAction(TileFarming::EFarmAction InAction)
{
	// Only the stylized set has action clips.
	if ( auto* FarmerAnim = Cast<UFarmerAnimInstance>( GetMesh()->GetAnimInstance() ) ) FarmerAnim->PlayFarmAction( InAction );
}

void AChillFarmGameCharacter::SetBackpackOpenAmount(float OpenAmount)
{
	auto* BackpackAnim = Cast<UBackpackAnimInstance>( BackpackMesh->GetAnimInstance() );
		if ( !ensureMsgf(BackpackAnim, TEXT("BackpackMesh needs an anim class derived from UBackpackAnimInstance")) ) return;
	BackpackAnim->SetOpenAmount( OpenAmount );
}

void AChillFarmGameCharacter::AddCameraZoom(float InNotches)
{
	TargetDistance = CameraRigRules::StepZoom(TargetDistance, InNotches, CameraRig);
}

void AChillFarmGameCharacter::StepCameraYaw(int32 InSteps)
{
	TargetYaw = CameraRigRules::StepYaw(TargetYaw, InSteps, CameraRig);
}

void AChillFarmGameCharacter::DragCameraYaw(float InMouseDelta)
{
	TargetYaw = FRotator::NormalizeAxis(TargetYaw + InMouseDelta * CameraRig.DragYawPerUnit);
}

void AChillFarmGameCharacter::LookOverShoulder(float InYaw, float InPitch)
{
	if (!bShoulderInput) return;
	// Free look follows the mouse directly. Leave Q/E the same yaw to start from on the way out.
	TargetYaw = CurrentYaw = FRotator::NormalizeAxis(CurrentYaw + InYaw);
	LookPitch = CameraRigRules::ClampLookPitch(LookPitch + InPitch);
}

void AChillFarmGameCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	CurrentDistance = CameraRigRules::EaseTowards(CurrentDistance, TargetDistance, CameraRig.ZoomEaseSpeed, DeltaSeconds);
	CurrentYaw = CameraRigRules::EaseAngleTowards(CurrentYaw, TargetYaw, CameraRig.YawEaseSpeed, DeltaSeconds);
	IndoorWeight = CameraRigRules::EaseTowards(IndoorWeight, bIndoors ? 1.f : 0.f, CameraRig.ZoomEaseSpeed, DeltaSeconds);
	ApplyCameraRig();
}

void AChillFarmGameCharacter::ApplyCameraRig()
{
	if (!SpringArm) return;
	const auto Pose = CameraRigRules::PoseForDistance(CurrentDistance, CameraRig, LookPitch);
	ShoulderWeight = Pose.ShoulderWeight;
	bShoulderInput = CameraRigRules::UsesShoulderInput(CurrentDistance, bShoulderInput, CameraRig);
	if (ShoulderWeight == 0.f) LookPitch = CameraRigRules::ShoulderPitch;

	SpringArm->TargetArmLength = CameraRigRules::IndoorArmLength(Pose, IndoorWeight, CameraRig);
	SpringArm->SetRelativeRotation(FRotator(Pose.Pitch, CurrentYaw, 0.f));
	SpringArm->TargetOffset.Z = Pose.Lift;
	SpringArm->SocketOffset.Y = Pose.SideOffset;
	constexpr float ShoulderCameraLagSpeedPerSecond = 25.f;
	SpringArm->CameraLagSpeed = FMath::Lerp(FarmingLagSpeed, ShoulderCameraLagSpeedPerSecond, ShoulderWeight);
	SpringArm->bDoCollisionTest = ShoulderWeight > 0.f;
	// Walls stop the camera only at the shoulder. On the way in from above it has to pass them.
	SpringArm->ProbeChannel = bIndoors && bShoulderInput ? ECC_Camera : CFGCollision::Ground;
	CameraComponent->SetFieldOfView(Pose.FieldOfView);
}

static FAutoConsoleCommandWithWorldAndArgs s_FarmerAnimStyleCommand(
	TEXT("CFG.Farmer.AnimStyle"),
	TEXT("Switches the player farmer's animation set: stylized or classic. No argument: prints the current one."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const auto* PlayerController = World ? World->GetFirstPlayerController() : nullptr;
		auto* Farmer = PlayerController ? Cast<AChillFarmGameCharacter>( PlayerController->GetPawn() ) : nullptr;
		if ( !Farmer )
		{
			UE_LOG(LogCFGCharacter, Warning, TEXT("CFG.Farmer.AnimStyle: no farmer to switch"));
			return;
		}

		const auto* StyleEnum = StaticEnum<EFarmerAnimStyle>();
		if ( Args.IsEmpty() )
		{
			UE_LOG(LogCFGCharacter, Display, TEXT("CFG.Farmer.AnimStyle: %s"), *StyleEnum->GetNameStringByValue( int64(Farmer->GetAnimStyle()) ));
			return;
		}

		const int64 Style = StyleEnum->GetValueByNameString( Args[0] );
		if ( Style == INDEX_NONE )
		{
			UE_LOG(LogCFGCharacter, Warning, TEXT("CFG.Farmer.AnimStyle: unknown style '%s', use stylized or classic"), *Args[0]);
			return;
		}
		Farmer->SetAnimStyle( EFarmerAnimStyle(Style) );
	}));
