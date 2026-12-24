#include "CropVisuals.h"

#include "CropSubsystem.h"
#include "CropType.h"
#include "PlaceableShapes.h"
#include "TileWorldSubsystem.h"
#include "WorldFillSettings.h"

#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"


ACropVisuals::ACropVisuals()
{
	PrimaryActorTick.bCanEverTick = false;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("RootComponent"));
	RootComponent->SetMobility(EComponentMobility::Static);
}

void ACropVisuals::Bind(UCropSubsystem& InCrops)
{
	if (auto* Old = Crops.Get()) Old->OnCropsChanged.RemoveAll(this);

	Crops = &InCrops;
	InCrops.OnCropsChanged.AddUObject(this, &ACropVisuals::HandleCropsChanged);
	RebuildAll();
}

void ACropVisuals::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (auto* Old = Crops.Get()) Old->OnCropsChanged.RemoveAll(this);
	Super::EndPlay(EndPlayReason);
}

void ACropVisuals::HandleCropsChanged(TConstArrayView<FIntPoint> InTiles)
{
	RebuildAll();
}

UStaticMesh* ACropVisuals::FindModel(const TSoftObjectPtr<UStaticMesh>& InModel)
{
	if (InModel.IsNull()) return nullptr;

	const auto Path = InModel.ToSoftObjectPath();
	if (const auto* Found = Models.Find(Path)) return *Found;

	auto* Model = UCropType::HasModel(InModel) ? InModel.LoadSynchronous() : nullptr;
	Models.Add(Path, Model);
	return Model;
}

UMaterialInterface* ACropVisuals::GetMaterial(const FCropStage& InStage)
{
	if (!InStage.Material.IsNull() || InStage.Color.A == 0) return InStage.Material.LoadSynchronous();

	auto& Tint = Tints.FindOrAdd(InStage.Color.DWColor());
	if (!Tint)
	{
		auto* Base = LoadObject<UMaterialInterface>(nullptr, PlaceableShapes::MaterialPath);
		Tint = Base ? UMaterialInstanceDynamic::Create(Base, this) : nullptr;
		if (Tint) Tint->SetVectorParameterValue(TEXT("Color"), FLinearColor(InStage.Color));
	}
	return Tint;
}

UHierarchicalInstancedStaticMeshComponent* ACropVisuals::GetComponent(UStaticMesh* InMesh, UMaterialInterface* InMaterial)
{
	const auto Key = InMesh->GetPathName() + TEXT("|") + GetPathNameSafe(InMaterial);
	if (auto* Found = Components.Find(Key)) return *Found;

	auto* Component = NewObject<UHierarchicalInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
	Component->SetStaticMesh(InMesh);
	if (InMaterial) Component->SetMaterial(0, InMaterial);
	// Custom data 0: how much the wind moves the crop (UCropType::WindResponse), read by M_ToonProp.
	Component->NumCustomDataFloats = 1;
	// The farming camera at its farthest is past the grass's distance, so crops keep to the trees' one.
	Component->SetWorldPositionOffsetDisableDistance(FMath::RoundToInt32(GetDefault<UWorldFillSettings>()->ResourceSwayDistance));

	// Crops are small and the player walks through them: they neither block nor affect navigation.
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->SetCanEverAffectNavigation(false);
	Component->SetupAttachment(RootComponent);
	Component->RegisterComponent();
	AddInstanceComponent(Component);

	Components.Add(Key, Component);
	return Component;
}

void ACropVisuals::RebuildAll()
{
	for (const auto& Pair : Components) if (Pair.Value) Pair.Value->ClearInstances();

	const auto* CropWorld = Crops.Get();
	const auto* TileWorld = CropWorld ? CropWorld->GetTileWorld() : nullptr;
	if (!TileWorld || !TileWorld->HasTiles()) return;

	struct FCropInstances
	{
		TArray<FTransform> Transforms;
		TArray<float> Wind;
	};

	const auto& Layout = TileWorld->GetLayout();
	TMap<UHierarchicalInstancedStaticMeshComponent*, FCropInstances> Instances;

	constexpr int32 PestCount = 4;
	FCropStage PestLook;
	PestLook.Color = FColor(60, 25, 70, 255);
	auto* PestMesh = CropWorld->CountPests() > 0 ? LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")) : nullptr;

	for (const auto& Pair : CropWorld->GetCrops())
	{
		const UCropType* Type = Pair.Value.Type;
		if (!Type || !Type->Stages.IsValidIndex(Pair.Value.State.Stage)) continue;

		const auto& Stage = Type->Stages[Pair.Value.State.Stage];
		const auto* Tile = TileWorld->GetGrid().FindTile(Pair.Key);
		if (!Tile) continue;

		// Eight of a giant crop's parts show nothing: the middle one stands for all of them.
		const auto Giant = CropWorld->FindGiant(Pair.Key);
		if (Giant && *Giant != Pair.Key) continue;

		// Loads the crop's art the first time it is drawn, unless something loaded it ahead
		// (AFarmStation does for the seeds it sells).
		auto* GiantModel = Giant ? FindModel(Type->GiantModel) : nullptr;
		auto* Model = GiantModel ? GiantModel : FindModel(Stage.Model);
		auto* Mesh = Model ? Model : Stage.Mesh.LoadSynchronous();
		if (!Mesh) continue;

		// A rotten crop has collapsed.
		constexpr double RottenHeight = 0.4;
		auto Scale = Model ? FVector::OneVector : Stage.Scale;
		if (GiantModel)
		{
			// At its own size, but never over the fields around its nine.
			constexpr double WidestModel = 2.9;
			const auto Size = GiantModel->GetBoundingBox().GetSize();
			Scale *= FMath::Min(1.0, Layout.TileSize * WidestModel / FMath::Max3(Size.X, Size.Y, 1.0));
		}
		else if (Giant)
		{
			// Almost as wide as its nine fields. Kept low: from the farming camera a tall one would hide the fields behind it.
			constexpr double GiantWidth = 2.7;
			constexpr double LowestGiant = 90.0;
			constexpr double TallestGiant = 150.0;
			const auto Plain = Mesh->GetBoundingBox().GetSize() * Scale;
			const auto Growth = Layout.TileSize * GiantWidth / FMath::Max3(Plain.X, Plain.Y, 1.0);
			const auto Height = FMath::Clamp(Plain.Z * Growth, LowestGiant, TallestGiant);
			Scale = FVector(Scale.X * Growth, Scale.Y * Growth, Scale.Z * Height / FMath::Max(Plain.Z, 1.0));
		}
		if (CropGrowth::GetRipeness(Pair.Value.State, *Type) == ECropRipeness::Rotten) Scale.Z *= RottenHeight;

		// Stand the mesh on the surface, centred on the tile, whatever its pivot.
		const auto Bounds = Mesh->GetBoundingBox();
		const FVector Offset(-Bounds.GetCenter().X * Scale.X, -Bounds.GetCenter().Y * Scale.Y, -Bounds.Min.Z * Scale.Z);
		const auto Location = Layout.TileCenter(Pair.Key, Tile->Height) + Offset;

		// A model brings its own material; the stage's material and color belong to the shape that stands in for it.
		auto& Group = Instances.FindOrAdd(GetComponent(Mesh, Model ? nullptr : GetMaterial(Stage)));
		Group.Transforms.Add(FTransform(FQuat::Identity, Location, Scale));
		// A giant crop is too heavy for the wind.
		Group.Wind.Add(Giant ? 0.f : Type->GetWindResponse(Pair.Value.State.Stage));

		if (Pair.Value.State.bPests && PestMesh)
		{
			// A few dark bugs on the crop's sides, big enough to be seen from the camera.
			const auto Size = Mesh->GetBoundingBox().GetSize() * Scale;
			const auto Middle = Layout.TileCenter(Pair.Key, Tile->Height);
			auto& Bugs = Instances.FindOrAdd(GetComponent(PestMesh, GetMaterial(PestLook)));
			for (int32 Bug = 0; Bug < PestCount; ++Bug)
			{
				const auto Angle = UE_DOUBLE_TWO_PI * Bug / PestCount;
				const FVector Side(FMath::Cos(Angle) * (Size.X * 0.4 + 6.0), FMath::Sin(Angle) * (Size.Y * 0.4 + 6.0), Size.Z * (0.35 + 0.15 * Bug) + 4.0);
				Bugs.Transforms.Add(FTransform(FQuat::Identity, Middle + Side, FVector(0.09, 0.09, 0.07)));
				Bugs.Wind.Add(0.f);
			}
		}
	}

	for (auto& Pair : Instances)
	{
		const auto Added = Pair.Key->AddInstances(Pair.Value.Transforms, true, true);
		for (int32 Index = 0; Index < Added.Num(); ++Index)
		{
			Pair.Key->SetCustomDataValue(Added[Index], 0, Pair.Value.Wind[Index], false);
		}
		Pair.Key->MarkRenderStateDirty();
	}
}
