#include "FaunaGroupActor.h"

#include "FaunaGroupSim.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"


namespace FaunaActorPrivate
{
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
	constexpr float PeckRate = 9.f;
	constexpr float LegSwingDegrees = 26.f;
	// Further and the neck would open.
	constexpr float AlertPitch = 6.f;
	constexpr float RestPitch = -4.f;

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

UStaticMeshComponent* AFaunaGroupActor::AddMesh(FBody& InOutBody, UStaticMesh* InMesh, const FVector& InLocation,
	EShown InShown, const FFaunaLook& InLook)
{
	auto* Mesh = NewObject<UStaticMeshComponent>(this);
	Mesh->SetupAttachment(InOutBody.Root);
	Mesh->SetStaticMesh(InMesh);
	Mesh->SetRelativeLocation(InLocation);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetCullDistance(FaunaActorPrivate::CullDistance);
	Mesh->SetCastShadow(InMesh->GetBounds().BoxExtent.GetMax() * 2.0 >= FaunaActorPrivate::ShadowSize);
	const auto Values = InLook.ToValues();
	for (int32 Index = 0; Index < Values.Num(); ++Index) Mesh->SetCustomPrimitiveDataFloat(Index, Values[Index]);
	Mesh->RegisterComponent();
	InOutBody.Parts.Add({ Mesh, InShown });
	return Mesh;
}

void AFaunaGroupActor::AddModel(FBody& InOutBody, const FString& InName, TConstArrayView<FName> InParts, EShown InShown, const FFaunaLook& InLook)
{
	// UFaunaSubsystem has them in memory already.
	const auto Load = [&InName](FName InPart) { return Cast<UStaticMesh>(FaunaModels::GetMeshPath(InName, InPart).TryLoad()); };
	auto* BodyMesh = Load(FaunaModels::BodyPart);
	if (!BodyMesh) return;

	AddMesh(InOutBody, BodyMesh, FVector::ZeroVector, InShown, InLook);
	for (const auto& Part : InParts)
	{
		auto* PartMesh = Load(Part);
		const auto* Joint = BodyMesh->FindSocket(Part);
		if (!PartMesh || !Joint) continue;

		const auto PartName = Part.ToString();
		const auto bWing = PartName.StartsWith(TEXT("Wing"));
		auto* Mesh = AddMesh(InOutBody, PartMesh, Joint->RelativeLocation, bWing ? EShown::InAir : InShown, InLook);
		if (bWing)
		{
			InOutBody.Wings.Add(Mesh);
		}
		else if (PartName.StartsWith(TEXT("Leg")))
		{
			InOutBody.Legs.Add(Mesh);
		}
		else
		{
			InOutBody.Neck = Mesh;
		}
	}
}

void AFaunaGroupActor::BuildNext(const FFaunaGroupSim& InSim, uint32 InSeed)
{
	const int32 Index = Bodies.Num();
	auto& Body = Bodies.AddDefaulted_GetRef();
	Body.Root = NewObject<USceneComponent>(this);
	Body.Root->SetupAttachment(RootComponent);
	Body.Root->RegisterComponent();
	Body.Model = InSim.GetKind().FindModel(Index, InSim.GetMembers()[Index].bYoung);
	if (!Body.Model) return;

	const auto Look = FaunaModels::MakeLook(Body.Model->Coat, HashCombineFast(InSeed, GetTypeHash(Index)));
	const auto bOwnAloft = !Body.Model->NameAloft.IsEmpty();
	AddModel(Body, Body.Model->Name, Body.Model->Parts, bOwnAloft ? EShown::OnGround : EShown::Always, Look);
	if (bOwnAloft) AddModel(Body, Body.Model->NameAloft, Body.Model->PartsAloft, EShown::InAir, Look);
}

void AFaunaGroupActor::SetPose(FBody& InOutBody, EPose InPose)
{
	if (InOutBody.Pose == InPose) return;

	InOutBody.Pose = InPose;
	for (const auto& Part : InOutBody.Parts)
	{
		const auto bSuits = Part.Shown == EShown::Always || (Part.Shown == EShown::InAir) == (InPose == EPose::InAir);
		Part.Mesh->SetVisibility(InPose != EPose::Hidden && bSuits);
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
		if (!Body.Model) continue;

		const auto bUnder = Member.State == EFaunaState::Under;
		const auto bFlying = Member.State == EFaunaState::Fly;
		SetPose(Body, bUnder ? EPose::Hidden : bFlying ? EPose::InAir : EPose::OnGround);
		if (bUnder) continue;

		Body.Clock += InDeltaSeconds;
		const auto bHurried = Member.State == EFaunaState::Flee || Member.State == EFaunaState::Dive;
		const auto bMoving = bHurried || Member.State == EFaunaState::Walk;

		auto NeckPitch = 0.f;
		if (Member.State == EFaunaState::Feed)
		{
			// Small feeders peck, big ones keep their heads down.
			const float Peck = Kind.Kind == EFaunaKind::Flyer ? 0.5f + 0.5f * FMath::Sin(Body.Clock * PeckRate + Index) : 1.f;
			NeckPitch = -Body.Model->FeedPitch * Peck;
		}
		else if (Member.State == EFaunaState::Alert)
		{
			NeckPitch = AlertPitch;
		}
		else if (Member.State == EFaunaState::Rest)
		{
			NeckPitch = RestPitch;
		}

		const float Sink = Member.State == EFaunaState::Rest ? Body.Model->RestDrop : 0.f;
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
		const float Scale = Member.Size * Kind.DrawScale * Body.Model->Scale;
		const double Z = Body.GroundZ + Member.Altitude + (Bob - Body.Sink) * Scale;
		Body.Root->SetWorldLocationAndRotation(FVector(Member.Position, Z), FRotator(0.0, Body.Yaw, 0.0));
		Body.Root->SetWorldScale3D(FVector(Scale));
		if (Body.Neck) Body.Neck->SetRelativeRotation(FRotator(Body.NeckPitch, 0.0, 0.0));

		for (int32 Leg = 0; Leg < Body.Legs.Num(); ++Leg)
		{
			// Diagonal pairs swing together.
			const float Side = Leg == 0 || Leg == 3 ? 1.f : -1.f;
			const float Swing = bMoving ? FMath::Sin(Step) * LegSwingDegrees * Side : 0.f;
			Body.Legs[Leg]->SetRelativeRotation(FRotator(Swing, 0.0, 0.0));
		}
		if (!bFlying) continue;

		const float Flap = FMath::Sin(Body.Clock * FlapRate + Index) * FlapDegrees;
		for (auto* Wing : Body.Wings)
		{
			const float Side = Wing->GetRelativeLocation().Y < 0.0 ? -1.f : 1.f;
			Wing->SetRelativeRotation(FRotator(0.0, 0.0, Side * Flap));
		}
	}
}
