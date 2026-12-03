#include "ChillFarmGameCharacter.h"

#include "BackpackAnimInstance.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/CharacterMovementComponent.h"

#include "Materials/Material.h"


static const auto s_CharacterCapsuleSize = FVector2D(42.f, 96.0f);

static const auto s_CharacterMovementRotationRate = FRotator(0.f, 640.f, 0.f);

// A narrower lens than the default 90: less stretching at the screen's edges when looking down from high up.
static constexpr auto s_CameraFieldOfView = 55.f;

static const FName s_BackpackSocketName(TEXT("BackpackSocket"));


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
	CharacterMovementComp->bConstrainToPlane = true;
	CharacterMovementComp->bSnapToPlaneAtStart = true;

	// The arm keeps its own world rotation: the farmer turns to walk, the camera does not swing with it.
	// Its pitch, yaw and length come from the camera rig every frame (ApplyCameraRig).
	SpringArm = CreateDefaultSubobject<USpringArmComponent>( TEXT("SpringArm") );
	SpringArm->SetupAttachment( RootComponent );
	SpringArm->SetUsingAbsoluteRotation(true);
	SpringArm->bEnableCameraLag = true;
	SpringArm->bEnableCameraRotationLag = false; // the rig eases the yaw itself
	SpringArm->CameraLagSpeed = 6.f;
	SpringArm->CameraLagMaxDistance = 400.f;
	SpringArm->TargetArmLength = CameraRig.StartDistance;
	SpringArm->SetRelativeRotation( FRotator(-CameraRigRules::PitchForDistance(CameraRig.StartDistance, CameraRig), CameraRig.StartYaw, 0.f) );
	SpringArm->bDoCollisionTest = false; // Trees and banks fade instead of pulling the camera in (D39)

	CameraComponent = CreateDefaultSubobject<UCameraComponent>( TEXT("CameraComponent") );
	CameraComponent->SetupAttachment( SpringArm, USpringArmComponent::SocketName );
	CameraComponent->bUsePawnControlRotation = false; // Camera does not rotate relative to arm
	CameraComponent->SetFieldOfView( s_CameraFieldOfView );

	// The socket's offset puts the mesh's origin where the pack sits on the back, so no relative transform here.
	BackpackMesh = CreateDefaultSubobject<USkeletalMeshComponent>( TEXT("BackpackMesh") );
	BackpackMesh->SetupAttachment( GetMesh(), s_BackpackSocketName );
	BackpackMesh->SetCollisionEnabled( ECollisionEnabled::NoCollision );
	BackpackMesh->SetGenerateOverlapEvents( false );

	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
}

void AChillFarmGameCharacter::BeginPlay()
{
	Super::BeginPlay();

	// Again here, in case BP_CFG_Character saved the arm from before it kept its own rotation.
	SpringArm->SetUsingAbsoluteRotation(true);
	SpringArm->bEnableCameraRotationLag = false;

	TargetDistance = CurrentDistance = CameraRigRules::StepZoom(CameraRig.StartDistance, 0.f, CameraRig);
	TargetYaw = CurrentYaw = FRotator::NormalizeAxis(CameraRig.StartYaw);
	ApplyCameraRig();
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

void AChillFarmGameCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	CurrentDistance = CameraRigRules::EaseTowards(CurrentDistance, TargetDistance, CameraRig.ZoomEaseSpeed, DeltaSeconds);
	CurrentYaw = CameraRigRules::EaseAngleTowards(CurrentYaw, TargetYaw, CameraRig.YawEaseSpeed, DeltaSeconds);
	ApplyCameraRig();
}

void AChillFarmGameCharacter::ApplyCameraRig()
{
	if (!SpringArm) return;
	SpringArm->TargetArmLength = CurrentDistance;
	SpringArm->SetRelativeRotation(FRotator(-CameraRigRules::PitchForDistance(CurrentDistance, CameraRig), CurrentYaw, 0.f));
}
