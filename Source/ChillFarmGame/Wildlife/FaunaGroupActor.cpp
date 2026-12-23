#include "FaunaGroupActor.h"

#include "FaunaGroupSim.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"


namespace FaunaActorPrivate
{
	// The engine's basic shapes are this big.
	constexpr double ShapeSize = 100.0;
	constexpr float CullDistance = 9000.f;
	// Parts smaller than this cast no shadow.
	constexpr double ShadowSize = 20.0;

	constexpr float TurnDegreesPerSecond = 480.f;
	constexpr float NeckDegreesPerSecond = 170.f;
	constexpr float SinkPerSecond = 80.f;
	// In the air the height under them is eased, or a step in the land would jolt them.
	constexpr float FlightEaseSpeed = 4.f;

	constexpr float FlapRate = 22.f;
	constexpr float FlapDegrees = 55.f;
	constexpr float FoldDegrees = 82.f;
	constexpr float PeckRate = 9.f;
	constexpr float LegSwingDegrees = 26.f;

	// How far down the head goes to feed, in degrees.
	float GetFeedPitch(EFaunaKind InKind)
	{
		switch (InKind)
		{
		case EFaunaKind::Walker: return 105.f;
		case EFaunaKind::Swimmer: return 70.f;
		case EFaunaKind::Flyer: return 55.f;
		default: return 30.f;
		}
	}

	// How high each step lifts it, and how far a step is, in centimetres.
	FVector2f GetGait(EFaunaKind InKind, bool bInHurried)
	{
		switch (InKind)
		{
		case EFaunaKind::Walker: return bInHurried ? FVector2f(16.f, 190.f) : FVector2f(3.f, 80.f);
		case EFaunaKind::Hopper: return bInHurried ? FVector2f(30.f, 130.f) : FVector2f(14.f, 45.f);
		case EFaunaKind::Flyer: return FVector2f(7.f, 22.f);
		case EFaunaKind::Diver: return FVector2f(30.f, 70.f);
		default: return FVector2f(1.f, 40.f);
		}
	}
}


AFaunaGroupActor::AFaunaGroupActor()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

USceneComponent* AFaunaGroupActor::AddJoint(USceneComponent* InParent, const FVector& InLocation)
{
	auto* Joint = NewObject<USceneComponent>(this);
	Joint->SetupAttachment(InParent);
	Joint->SetRelativeLocation(InLocation);
	Joint->RegisterComponent();
	return Joint;
}

void AFaunaGroupActor::AddShape(USceneComponent* InParent, UStaticMesh* InMesh, const FVector& InLocation, const FVector& InSize,
	float InPitch, UMaterialInstanceDynamic* InMaterial)
{
	auto* Part = NewObject<UStaticMeshComponent>(this);
	Part->SetupAttachment(InParent);
	Part->SetStaticMesh(InMesh);
	Part->SetRelativeLocationAndRotation(InLocation, FRotator(InPitch, 0.f, 0.f));
	Part->SetRelativeScale3D(InSize / FaunaActorPrivate::ShapeSize);
	if (InMaterial) Part->SetMaterial(0, InMaterial);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetGenerateOverlapEvents(false);
	Part->SetCanEverAffectNavigation(false);
	Part->SetCullDistance(FaunaActorPrivate::CullDistance);
	Part->SetCastShadow(InSize.GetMax() >= FaunaActorPrivate::ShadowSize);
	Part->RegisterComponent();
}

void AFaunaGroupActor::Build(const FFaunaSpecies& InSpecies, int32 InCount,
	TFunctionRef<UMaterialInstanceDynamic*(const FLinearColor&)> InMaterial)
{
	auto* Ball = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	auto* Rod = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	auto* Cone = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"));

	Bodies.SetNum(InCount);
	for (int32 Index = 0; Index < InCount; ++Index)
	{
		auto& Body = Bodies[Index];
		Body.Root = AddJoint(RootComponent, FVector::ZeroVector);
		Body.Neck = AddJoint(Body.Root, InSpecies.Neck);
		for (const auto& Part : InSpecies.Parts)
		{
			if (Part.Who == EFaunaWho::First && Index != 0) continue;
			if (Part.Who == EFaunaWho::Even && Index % 2 != 0) continue;
			if (Part.Who == EFaunaWho::Odd && Index % 2 == 0) continue;

			auto* Mesh = Part.Shape == EFaunaShape::Ball ? Ball : Part.Shape == EFaunaShape::Rod ? Rod : Cone;
			auto* Material = InMaterial(Part.Color);
			auto* Parent = Part.Joint == EFaunaJoint::Head ? Body.Neck : Body.Root;
			auto Location = Part.Offset;
			if (Part.Joint == EFaunaJoint::Leg)
			{
				Parent = AddJoint(Body.Root, Part.Offset);
				Body.Legs.Add(Parent);
				Location = FVector(0.0, 0.0, -Part.Size.Z * 0.5);
			}
			else if (Part.Joint == EFaunaJoint::Wing)
			{
				Parent = AddJoint(Body.Root, Part.Offset);
				Body.Wings.Add(Parent);
				Location = FVector(0.0, FMath::Sign(Part.Offset.Y) * Part.Size.Y * 0.5, 0.0);
			}
			AddShape(Parent, Mesh, Location, Part.Size, Part.Pitch, Material);
		}
	}
}

void AFaunaGroupActor::Show(const FFaunaGroupSim& InSim, TFunctionRef<double(const FVector2D&)> InGroundZ, float InDeltaSeconds)
{
	using namespace FaunaActorPrivate;

	const auto& Kind = InSim.GetKind();
	const auto Members = InSim.GetMembers();
	for (int32 Index = 0; Index < FMath::Min(Members.Num(), Bodies.Num()); ++Index)
	{
		const auto& Member = Members[Index];
		auto& Body = Bodies[Index];
		const auto bUnder = Member.State == EFaunaState::Under;
		if (Body.Root->IsVisible() == bUnder) Body.Root->SetVisibility(!bUnder, true);
		if (bUnder) continue;

		Body.Clock += InDeltaSeconds;
		const auto bFlying = Member.State == EFaunaState::Fly;
		const auto bHurried = Member.State == EFaunaState::Flee || Member.State == EFaunaState::Dive;
		const auto bMoving = bHurried || Member.State == EFaunaState::Walk;

		auto NeckPitch = 0.f;
		if (Member.State == EFaunaState::Feed)
		{
			// Small feeders peck, big ones keep their heads down.
			const float Peck = Kind.Kind == EFaunaKind::Flyer ? 0.5f + 0.5f * FMath::Sin(Body.Clock * PeckRate + Index) : 1.f;
			NeckPitch = -GetFeedPitch(Kind.Kind) * Peck;
		}
		else if (Member.State == EFaunaState::Alert) NeckPitch = 12.f;
		else if (Member.State == EFaunaState::Rest) NeckPitch = -8.f;

		const float Sink = Member.State == EFaunaState::Rest ? Kind.RestDrop : 0.f;
		if (!Body.bPlaced)
		{
			Body.Yaw = Member.Yaw;
			Body.NeckPitch = NeckPitch;
			Body.Sink = Sink;
			Body.bPlaced = true;
		}
		Body.Yaw = FMath::FixedTurn(Body.Yaw, Member.Yaw, TurnDegreesPerSecond * InDeltaSeconds);
		Body.NeckPitch = FMath::FInterpConstantTo(Body.NeckPitch, NeckPitch, InDeltaSeconds, NeckDegreesPerSecond);
		Body.Sink = FMath::FInterpConstantTo(Body.Sink, Sink, InDeltaSeconds, SinkPerSecond);

		const auto Gait = GetGait(Kind.Kind, bHurried);
		const float Step = Member.Stride / Gait.Y * UE_PI;
		const float Bob = bMoving ? FMath::Abs(FMath::Sin(Step)) * Gait.X : 0.f;

		const double Under = InGroundZ(Member.Position);
		Body.GroundZ = bFlying ? FMath::FInterpTo(Body.GroundZ, Under, static_cast<double>(InDeltaSeconds), static_cast<double>(FlightEaseSpeed)) : Under;
		const float Scale = Member.Size * Kind.DrawScale;
		const double Z = Body.GroundZ + Member.Altitude + (Bob - Body.Sink) * Scale;
		Body.Root->SetWorldLocationAndRotation(FVector(Member.Position, Z), FRotator(0.0, Body.Yaw, 0.0));
		Body.Root->SetWorldScale3D(FVector(Scale));
		Body.Neck->SetRelativeRotation(FRotator(Body.NeckPitch, 0.0, 0.0));

		for (int32 Leg = 0; Leg < Body.Legs.Num(); ++Leg)
		{
			// Diagonal pairs swing together.
			const float Side = Leg == 0 || Leg == 3 ? 1.f : -1.f;
			const float Swing = bMoving ? FMath::Sin(Step) * LegSwingDegrees * Side : 0.f;
			Body.Legs[Leg]->SetRelativeRotation(FRotator(Swing, 0.0, 0.0));
		}
		for (int32 Wing = 0; Wing < Body.Wings.Num(); ++Wing)
		{
			const float Side = Body.Wings[Wing]->GetRelativeLocation().Y < 0.0 ? -1.f : 1.f;
			const float Flap = bFlying ? FMath::Sin(Body.Clock * FlapRate + Index) * FlapDegrees : 0.f;
			// Folded along the back unless it flies.
			Body.Wings[Wing]->SetRelativeRotation(FRotator(0.0, bFlying ? 0.f : Side * FoldDegrees, Side * Flap));
		}
	}
}
