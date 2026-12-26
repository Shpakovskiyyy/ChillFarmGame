#include "PlaceableVisuals.h"

#include "DayCycleSubsystem.h"
#include "LampRules.h"
#include "PlaceableShapes.h"
#include "PlaceableSubsystem.h"
#include "SkyMath.h"
#include "TileWorldSubsystem.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"


namespace PlaceableVisualsPrivate
{
	// Times the strength of every fire and lamp. M_PP_Toon draws what they add to the night as pools of light.
	TAutoConsoleVariable<float> CVarLightScale(
		TEXT("CFG.Lights.Scale"),
		1.f,
		TEXT("Debug: times the strength of the lights of lamps and fires (fires when they are drawn next)."));

	// Unlit, made by -run=MoodSetup for the fireflies: the toon bands would darken any other colour at night.
	const TCHAR* const GlowPath = TEXT("/Game/ChillFarmGame/Rendering/M_MoodGlow.M_MoodGlow");
	const FLinearColor LanternColor(1.f, 0.72f, 0.32f);

	constexpr float FireLightIntensity = 12000.f;
	constexpr float FireLightRadius = 700.f;
	constexpr double FireLightHeight = 70.0;

	constexpr float LampLightIntensity = 25000.f;
	constexpr float LampLightRadius = 900.f;
	constexpr double LampLightHeight = 195.0;
	// The dusk is slow, so the lamps need not follow it every frame.
	constexpr float LampTickSeconds = 0.25f;

	const FIntPoint Neighbours[] = { { 0, -1 }, { 1, 0 }, { 0, 1 }, { -1, 0 } };
}


APlaceableVisuals::APlaceableVisuals()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = PlaceableVisualsPrivate::LampTickSeconds;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void APlaceableVisuals::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const auto Brightness = GetLampBrightness(GetWorld());
	for (const auto& Pair : Drawn) ShowLamp(Pair.Value, Brightness);
}

void APlaceableVisuals::ShowLamp(const FPlaceablePieces& InPieces, float InBrightness)
{
	using namespace PlaceableVisualsPrivate;

	const auto bShines = InBrightness > 0.f;
	if (UPointLightComponent* Lamp = InPieces.Lamp)
	{
		Lamp->SetIntensity(LampLightIntensity * InBrightness * CVarLightScale.GetValueOnGameThread());
		Lamp->SetVisibility(bShines);
	}
	if (UStaticMeshComponent* Lantern = InPieces.Lantern)
	{
		// Without the asset it stays as by day.
		UMaterialInterface* Night = bShines ? GetGlow(LanternColor) : nullptr;
		Lantern->SetMaterial(0, Night ? Night : InPieces.LanternByDay.Get());
	}
}

float APlaceableVisuals::GetLampBrightness(const UWorld* InWorld)
{
	const auto* DayCycle = InWorld ? InWorld->GetSubsystem<UDayCycleSubsystem>() : nullptr;
	if (!DayCycle) return 0.f;
	const auto Time = SkyMath::Evaluate(FSkySunPath(), DayCycle->GetDay(), DayCycle->GetTimeOfDay01());
	return LampRules::GetBrightness(Time.ClockHour, SkyMath::GetNightAmount(Time));
}

void APlaceableVisuals::Bind(UPlaceableSubsystem& InPlaceables)
{
	Placeables = &InPlaceables;
	InPlaceables.OnPlaceablesChanged.AddUObject(this, &APlaceableVisuals::HandleChanged);
	InPlaceables.OnPlaceablesReset.AddUObject(this, &APlaceableVisuals::RedrawAll);
	RedrawAll();
}

void APlaceableVisuals::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (auto* Subsystem = Placeables.Get())
	{
		Subsystem->OnPlaceablesChanged.RemoveAll(this);
		Subsystem->OnPlaceablesReset.RemoveAll(this);
	}
	Super::EndPlay(EndPlayReason);
}

bool APlaceableVisuals::FindTileOf(const UPrimitiveComponent* InComponent, FIntPoint& OutTile) const
{
	const auto* Tile = TileOfComponent.Find(InComponent);
	if (!Tile) return false;
	OutTile = *Tile;
	return true;
}

void APlaceableVisuals::HandleChanged(TConstArrayView<FIntPoint> InTiles)
{
	// A fence that came or went also turns the fences next to it.
	TSet<FIntPoint> Affected;
	for (const auto& Tile : InTiles)
	{
		Affected.Add(Tile);
		for (const auto& Offset : PlaceableVisualsPrivate::Neighbours) Affected.Add(Tile + Offset);
	}
	for (const auto& Tile : Affected) Redraw(Tile);
}

void APlaceableVisuals::RedrawAll()
{
	TArray<FIntPoint> Old;
	Drawn.GetKeys(Old);
	for (const auto& Tile : Old) Remove(Tile);

	const auto* Subsystem = Placeables.Get();
	if (!Subsystem) return;
	for (const auto& Pair : Subsystem->GetThings()) Redraw(Pair.Key);
}

void APlaceableVisuals::Redraw(const FIntPoint& InTile)
{
	using namespace PlaceableVisualsPrivate;

	const auto* Subsystem = Placeables.Get();
	const auto* Tiles = Subsystem ? Subsystem->GetTileWorld() : nullptr;
	const auto* Thing = Subsystem ? Subsystem->FindThing(InTile) : nullptr;
	const auto* Tile = Tiles ? Tiles->GetGrid().FindTile(InTile) : nullptr;
	if (!Thing || !Thing->Type || !Tile)
	{
		Remove(InTile);
		return;
	}

	const UPlaceableType& Type = *Thing->Type;
	const auto bFence = Type.Kind == EPlaceableKind::Fence || Type.Kind == EPlaceableKind::Gate;
	const uint8 Mask = bFence ? Subsystem->GetFenceMask(InTile) : 0;
	const auto bLit = PlaceableRules::IsFireLit(*Thing);
	const auto TreeStage = PlaceableRules::GetTreeStage(*Thing);
	if (const auto* Old = Drawn.Find(InTile); Old && Old->Type == &Type && Old->FenceMask == Mask && Old->bLit == bLit
		&& Old->TreeStage == TreeStage) return;

	Remove(InTile);
	FPlaceablePieces Pieces;
	Pieces.Type = &Type;
	Pieces.FenceMask = Mask;
	Pieces.bLit = bLit;
	Pieces.TreeStage = TreeStage;

	const auto Centre = Tiles->GetLayout().TileCenter(InTile, TileData::GetTopLevel(*Tile));
	const FRotator Turn(0.0, PlaceableShapes::GetYaw(Type, Mask), 0.0);
	auto AddMesh = [this, &Pieces, &Type, &InTile](UStaticMesh* InMesh, const FTransform& InTransform, UMaterialInterface* InMaterial)
	{
		// M_ToonProp gives the season's colours only to instances the wind moves. A little, so the fruit stays on.
		constexpr float TreeWindResponse = 0.1f;
		auto* Tree = Type.Kind == EPlaceableKind::FruitTree ? NewObject<UInstancedStaticMeshComponent>(this) : nullptr;
		auto* Component = Tree ? Tree : NewObject<UStaticMeshComponent>(this);
		Component->SetStaticMesh(InMesh);
		if (Tree)
		{
			Tree->SetNumCustomDataFloats(1);
			Tree->AddInstance(FTransform::Identity);
			Tree->SetCustomDataValue(0, 0, TreeWindResponse);
		}
		if (InMaterial) Component->SetMaterial(0, InMaterial);
		Component->SetWorldTransform(InTransform);
		Component->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
		Component->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
		if (!Type.BlocksWalking()) Component->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		Component->SetCanEverAffectNavigation(Type.BlocksWalking());
		Component->SetupAttachment(RootComponent);
		Component->RegisterComponent();
		Pieces.Components.Add(Component);
		TileOfComponent.Add(Component, InTile);
	};

	if (auto* Mesh = bFence ? nullptr : Type.Mesh.LoadSynchronous())
	{
		AddMesh(Mesh, FTransform(Centre), nullptr);
	}
	else
	{
		for (const auto& Shape : PlaceableShapes::Get(Type, Mask, bLit, TreeStage))
		{
			const FTransform Transform(Turn + FRotator(0.0, Shape.Yaw, 0.0), Centre + Turn.RotateVector(Shape.Location), Shape.Scale);
			UMaterialInterface* Material = Shape.bPainted ? nullptr : GetMaterial(Shape.Color);
			if (Shape.bBurns) Material = GetGlow(FLinearColor(Shape.Color));
			AddMesh(LoadObject<UStaticMesh>(nullptr, Shape.Mesh), Transform, Material);
			if (!Shape.bGlows) continue;
			Pieces.Lantern = Cast<UStaticMeshComponent>(Pieces.Components.Last());
			Pieces.LanternByDay = Material;
		}
	}

	if (bLit)
	{
		AddLight(Centre + FVector(0.0, 0.0, FireLightHeight), FireLightIntensity * CVarLightScale.GetValueOnGameThread(), FireLightRadius, Pieces);
	}
	if (Type.Kind == EPlaceableKind::LampPost)
	{
		Pieces.Lamp = AddLight(Centre + FVector(0.0, 0.0, LampLightHeight), 0.f, LampLightRadius, Pieces);
		ShowLamp(Pieces, GetLampBrightness(GetWorld()));
	}
	Drawn.Add(InTile, MoveTemp(Pieces));
}

UPointLightComponent* APlaceableVisuals::AddLight(const FVector& InLocation, float InIntensity, float InRadius, FPlaceablePieces& InOutPieces)
{
	auto* Light = NewObject<UPointLightComponent>(this);
	Light->SetMobility(EComponentMobility::Movable);
	Light->SetWorldLocation(InLocation);
	Light->SetIntensity(InIntensity);
	Light->SetAttenuationRadius(InRadius);
	Light->SetLightColor(FLinearColor(1.f, 0.55f, 0.2f));
	Light->SetCastShadows(false);
	// M_PP_Toon divides the light by the ground's colour, so a highlight on red earth reads as blue: a hole in the pool.
	Light->SetSpecularScale(0.f);
	Light->SetupAttachment(RootComponent);
	Light->RegisterComponent();
	InOutPieces.Components.Add(Light);
	return Light;
}

void APlaceableVisuals::Remove(const FIntPoint& InTile)
{
	FPlaceablePieces Pieces;
	if (!Drawn.RemoveAndCopyValue(InTile, Pieces)) return;
	for (USceneComponent* Component : Pieces.Components)
	{
		if (!Component) continue;
		if (const auto* Primitive = Cast<UPrimitiveComponent>(Component)) TileOfComponent.Remove(Primitive);
		Component->DestroyComponent();
	}
}

UMaterialInstanceDynamic* APlaceableVisuals::GetGlow(const FLinearColor& InColor)
{
	auto& Glow = Glows.FindOrAdd(InColor.ToFColorSRGB().DWColor());
	if (!Glow)
	{
		auto* Base = LoadObject<UMaterialInterface>(nullptr, PlaceableVisualsPrivate::GlowPath);
		Glow = Base ? UMaterialInstanceDynamic::Create(Base, this) : nullptr;
		if (Glow) Glow->SetVectorParameterValue(TEXT("Color"), InColor);
	}
	return Glow;
}

UMaterialInstanceDynamic* APlaceableVisuals::GetMaterial(const FColor& InColor)
{
	auto& Material = Materials.FindOrAdd(InColor.DWColor());
	if (!Material)
	{
		auto* Base = LoadObject<UMaterialInterface>(nullptr, PlaceableShapes::MaterialPath);
		Material = Base ? UMaterialInstanceDynamic::Create(Base, this) : nullptr;
		if (Material) Material->SetVectorParameterValue(TEXT("Color"), FLinearColor(InColor));
	}
	return Material;
}
