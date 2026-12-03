#include "ChillFarmGameCharacter.h"

#include "BackpackAnimInstance.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "FarmerAnimInstance.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"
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

static constexpr auto s_TargetSpringArmLength = 500.f;
static const auto s_SpringArmRelativeRotation = FRotator(-25.f, 0.f, 0.f);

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
	CharacterMovementComp->MaxAcceleration = s_MaxAcceleration;
	CharacterMovementComp->BrakingDecelerationWalking = s_BrakingDecelerationWalking;
	CharacterMovementComp->bConstrainToPlane = true;
	CharacterMovementComp->bSnapToPlaneAtStart = true;
	
	SpringArm = CreateDefaultSubobject<USpringArmComponent>( TEXT("SpringArm") );
	SpringArm->SetupAttachment( RootComponent );
	SpringArm->SetUsingAbsoluteRotation(false); // Should SpringArm rotate when the character does
	SpringArm->bEnableCameraLag = true;
	SpringArm->bEnableCameraRotationLag = true;
	SpringArm->CameraLagSpeed = 4.f;
	SpringArm->TargetArmLength = s_TargetSpringArmLength;
	SpringArm->SetRelativeRotation( s_SpringArmRelativeRotation );
	SpringArm->bDoCollisionTest = false; // Don't want to pull camera in when it collides with level

	
	CameraComponent = CreateDefaultSubobject<UCameraComponent>( TEXT("CameraComponent") );
	CameraComponent->SetupAttachment( SpringArm, USpringArmComponent::SocketName );
	CameraComponent->bUsePawnControlRotation = false; // Camera does not rotate relative to arm

	// The socket's offset puts the mesh's origin where the pack sits on the back, so no relative transform here.
	BackpackMesh = CreateDefaultSubobject<USkeletalMeshComponent>( TEXT("BackpackMesh") );
	BackpackMesh->SetupAttachment( GetMesh(), s_BackpackSocketName );
	BackpackMesh->SetCollisionEnabled( ECollisionEnabled::NoCollision );
	BackpackMesh->SetGenerateOverlapEvents( false );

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
	SetAnimStyle( AnimStyle );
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

void AChillFarmGameCharacter::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
}

static FAutoConsoleCommandWithWorldAndArgs s_FarmerAnimStyleCommand(
	TEXT("CFG.Farmer.AnimStyle"),
	TEXT("Switches the player farmer's animation set: stylized or classic. No argument: prints the current one."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const APlayerController* PlayerController = World ? World->GetFirstPlayerController() : nullptr;
		auto* Farmer = PlayerController ? Cast<AChillFarmGameCharacter>( PlayerController->GetPawn() ) : nullptr;
		if ( !Farmer )
		{
			UE_LOG(LogCFGCharacter, Warning, TEXT("CFG.Farmer.AnimStyle: no farmer to switch"));
			return;
		}

		const UEnum* StyleEnum = StaticEnum<EFarmerAnimStyle>();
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
