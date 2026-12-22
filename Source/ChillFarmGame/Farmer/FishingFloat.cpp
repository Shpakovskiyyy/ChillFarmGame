#include "FishingFloat.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"


namespace FishingFloatPrivate
{
	constexpr double BallScale = 0.14;
	constexpr double LineScale = 0.008;
	// The engine's shapes are this long.
	constexpr double ShapeSize = 100.0;
	// Where the line leaves the rod, above the farmer's middle.
	constexpr double RodHeight = 70.0;

	constexpr float IdleBobHeight = 1.5f;
	constexpr float IdleBobSpeed = 2.f;
	constexpr float BiteBobHeight = 8.f;
	constexpr float BiteBobSpeed = 18.f;
}


AFishingFloat::AFishingFloat()
{
	PrimaryActorTick.bCanEverTick = true;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Ball = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Ball"));
	Line = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Line"));
	for (UStaticMeshComponent* Mesh : { Ball.Get(), Line.Get() })
	{
		Mesh->SetupAttachment(RootComponent);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCanEverAffectNavigation(false);
	}
}

void AFishingFloat::BeginPlay()
{
	Super::BeginPlay();

	Ball->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
	Line->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));
	auto* ShapeMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (!ShapeMaterial) return;

	auto* Red = UMaterialInstanceDynamic::Create(ShapeMaterial, this);
	Red->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.85f, 0.12f, 0.08f));
	Ball->SetMaterial(0, Red);
	Line->SetMaterial(0, ShapeMaterial);
}

void AFishingFloat::Place(const FVector& InFrom, const FVector& InWater)
{
	using namespace FishingFloatPrivate;

	SetActorLocation(InWater);
	Ball->SetRelativeScale3D(FVector(BallScale));

	// The cylinder stands along Z: turn it into the line's direction.
	const auto Rod = InFrom + FVector(0.0, 0.0, RodHeight) - InWater;
	Line->SetRelativeLocationAndRotation(Rod * 0.5, FRotationMatrix::MakeFromZ(Rod).ToQuat());
	Line->SetRelativeScale3D(FVector(LineScale, LineScale, Rod.Size() / ShapeSize));
}

void AFishingFloat::Tick(float DeltaSeconds)
{
	using namespace FishingFloatPrivate;

	Super::Tick(DeltaSeconds);
	Seconds += DeltaSeconds;
	const auto Height = bBiting ? -BiteBobHeight * FMath::Abs(FMath::Sin(Seconds * BiteBobSpeed)) : IdleBobHeight * FMath::Sin(Seconds * IdleBobSpeed);
	Ball->SetRelativeLocation(FVector(0.0, 0.0, Height));
}
