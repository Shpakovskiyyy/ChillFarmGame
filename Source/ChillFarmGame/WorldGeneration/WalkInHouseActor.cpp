#include "WalkInHouseActor.h"

#include "ChillFarmGameCharacter.h"
#include "PlaceableVisuals.h"
#include "TileWorldSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace WalkInHouseActorPrivate
{
	constexpr double CubeHalf = 50.0; // The engine cube has its pivot in the middle.
	constexpr float FadeSeconds = 0.35f;

	TAutoConsoleVariable<float> CVarHouseLight(
		TEXT("CFG.House.Light"),
		1.f,
		TEXT("Debug: times the strength of the lamp in a house."));

	// M_PP_Toon shows lamplight in two steps, so light that falls off as it really does is a small bright ring in a
	// dark room. This falls off gently instead: the strength is what a surface facing the lamp gets, and it reaches
	// the far corners of the largest house.
	constexpr float RoomLightStrength = 4.8f; // Stronger, the floor gets a bright circle and the grass outside a glare.
	constexpr float RoomLightFalloff = 1.f;
	constexpr double RoomLightReach = 4.0; // Times half the width of the house.
	// Unlit, as for the lamp posts (see PlaceableVisuals.cpp).
	const TCHAR* const GlassGlowPath = TEXT("/Game/ChillFarmGame/Rendering/M_MoodGlow.M_MoodGlow");
}

AWalkInHouse::AWalkInHouse()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork; // After the camera has moved.
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AWalkInHouse::Build(int32 InTiles, double InTileSize)
{
	using namespace WalkInHouse;

	if (!Parts.IsEmpty()) return;
	HalfWidth = GetHalfWidth(InTiles, InTileSize);
	auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	auto* Plain = LoadObject<UMaterialInterface>(nullptr, FadeMaterialPath);
	// Without the asset the parts still go, only at once.
	if (!Plain) Plain = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	for (const auto& Shape : MakeParts(InTiles, InTileSize))
	{
		auto* Mesh = NewObject<UStaticMeshComponent>(this);
		Mesh->SetStaticMesh(Cube);
		Mesh->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
		// The shoulder camera stays within the walls, but furniture does not push it.
		if (Shape.Part == EPart::Furniture || Shape.Part == EPart::Lamp) Mesh->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
		if (Shape.Part == EPart::Roof)
		{
			Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Mesh->SetCanEverAffectNavigation(false);
		}
		UMaterialInstanceDynamic* Material = nullptr;
		if (Plain)
		{
			Material = UMaterialInstanceDynamic::Create(Plain, this);
			Material->SetVectorParameterValue(ColorParameter, Shape.Color);
			Mesh->SetMaterial(0, Material);
		}
		if (Shape.Part == EPart::Lamp)
		{
			LampGlass = Mesh;
			GlassByDay = Material;
		}
		Mesh->SetupAttachment(RootComponent);
		Mesh->SetRelativeTransform(FTransform(FRotator(0.0, 0.0, Shape.Roll), Shape.Centre, Shape.HalfSize / WalkInHouseActorPrivate::CubeHalf));
		Mesh->RegisterComponent();
		Parts.Add({ Mesh, Material, Shape });
	}

	GlassByNight = LoadObject<UMaterialInterface>(nullptr, WalkInHouseActorPrivate::GlassGlowPath);
	Light = NewObject<UPointLightComponent>(this);
	Light->SetMobility(EComponentMobility::Movable);
	Light->SetupAttachment(RootComponent);
	Light->SetRelativeLocation(GetLightSpot(InTiles, InTileSize));
	Light->bUseInverseSquaredFalloff = false;
	Light->SetLightFalloffExponent(WalkInHouseActorPrivate::RoomLightFalloff);
	Light->SetAttenuationRadius(HalfWidth * WalkInHouseActorPrivate::RoomLightReach);
	Light->SetLightColor(FLinearColor(1.f, 0.55f, 0.2f));
	Light->SetSpecularScale(0.f); // See APlaceableVisuals::AddLight.
	Light->RegisterComponent(); // With shadows, so the walls keep the light in and it falls out of the windows.
	ShowLamp();

	const auto* Tiles = GetWorld()->GetSubsystem<UTileWorldSubsystem>();
	if (!Tiles) return;
	const auto NW = Tiles->GetLayout().WorldToTile(GetActorLocation() - FVector((InTiles - 1) * InTileSize / 2.0, (InTiles - 1) * InTileSize / 2.0, 0.0));
	for (int32 Y = 0; Y < InTiles; ++Y)
	{
		for (int32 X = 0; X < InTiles; ++X) Ground.Add(NW + FIntPoint(X, Y));
	}
	SetGroundTaken(true);
}

// Like a village building's ground: not the player's doing, so it is not saved.
void AWalkInHouse::SetGroundTaken(bool bInTaken)
{
	auto* Tiles = GetWorld() ? GetWorld()->GetSubsystem<UTileWorldSubsystem>() : nullptr;
	if (!Tiles || !Tiles->HasTiles() || Ground.IsEmpty()) return;
	FTileChangeContext Context;
	Context.Source = ETileMutationSource::WorldGeneration;
	Context.Step = TEXT("Walk-in house");
	Tiles->MutateTiles(Ground, FTileMutation().SetFlag(ETileFlags::Occupied, bInTaken), Context);
}

void AWalkInHouse::ShowLamp()
{
	const auto Brightness = APlaceableVisuals::GetLampBrightness(GetWorld()) * WalkInHouseActorPrivate::CVarHouseLight.GetValueOnGameThread();
	if (!Light || Brightness == LampBrightness) return;
	LampBrightness = Brightness;
	const auto bShines = Brightness > 0.f;
	Light->SetIntensity(WalkInHouseActorPrivate::RoomLightStrength * Brightness);
	Light->SetVisibility(bShines);
	// By day the sun shines in where a wall made way. At night such a wall still keeps the lamplight in.
	for (const auto& Part : Parts) if (auto* Mesh = Part.Mesh.Get()) Mesh->SetCastHiddenShadow(bShines);
	if (LampGlass) LampGlass->SetMaterial(0, bShines && GlassByNight ? GlassByNight : GlassByDay);
}

void AWalkInHouse::ShowPart(FBuiltPart& InOutPart, float InShown) const
{
	using namespace WalkInHouse;

	if (InOutPart.Shown == InShown) return;
	InOutPart.Shown = InShown;
	auto* Mesh = InOutPart.Mesh.Get();
	if (!Mesh) return;

	// Out of sight only: the wall still blocks. By day its shadow goes with it, so the room is lit.
	Mesh->SetVisibility(InShown > 0.f);
	if (auto* Material = InOutPart.Material.Get()) Material->SetScalarParameterValue(ShownParameter, InShown);
}

void AWalkInHouse::Tick(float InDeltaSeconds)
{
	Super::Tick(InDeltaSeconds);

	ShowLamp();
	const auto* Controller = GetWorld()->GetFirstPlayerController();
	if (!Controller || !Controller->PlayerCameraManager) return;
	auto* Farmer = Cast<AChillFarmGameCharacter>(Controller->GetPawn());
	if (!Farmer) return;

	const auto& Frame = GetActorTransform();
	bInside = WalkInHouse::IsInside(Frame.InverseTransformPosition(Farmer->GetActorLocation()), HalfWidth, bInside);
	Farmer->SetIndoors(bInside);
	const auto Camera = Frame.InverseTransformPosition(Controller->PlayerCameraManager->GetCameraLocation());
	const auto Step = InDeltaSeconds / WalkInHouseActorPrivate::FadeSeconds;
	for (auto& Part : Parts)
	{
		const auto bGone = bInside && WalkInHouse::MakesWay(Part.Shape.Part, Part.Shape.Side, Camera, HalfWidth);
		ShowPart(Part, FMath::Clamp(Part.Shown + (bGone ? -Step : Step), 0.f, 1.f));
	}
}

void AWalkInHouse::EndPlay(const EEndPlayReason::Type InReason)
{
	const auto* Controller = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	auto* Farmer = Controller ? Cast<AChillFarmGameCharacter>(Controller->GetPawn()) : nullptr;
	if (bInside && Farmer) Farmer->SetIndoors(false);
	if (InReason == EEndPlayReason::Destroyed) SetGroundTaken(false);
	Super::EndPlay(InReason);
}

bool AWalkInHouse::IsFarmerInside(const FVector& InFarmer) const
{
	return WalkInHouse::IsInside(GetActorTransform().InverseTransformPosition(InFarmer), HalfWidth, false);
}

FVector AWalkInHouse::GetRoomSpot() const
{
	return GetActorTransform().TransformPosition(FVector(HalfWidth * 0.2, 0.0, WalkInHouse::FloorHeight));
}

FVector AWalkInHouse::GetDoorSpot() const
{
	constexpr double StepsOut = 150.0;
	return GetActorTransform().TransformPosition(FVector(0.0, HalfWidth + StepsOut, 0.0));
}
