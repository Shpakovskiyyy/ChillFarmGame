#include "PCGWorldFillNodes.h"

#include "DecorationSet.h"
#include "PCGWorldFillCommon.h"
#include "ResourceLook.h"
#include "ResourceSubsystem.h"
#include "TerrainSettings.h"
#include "TileTerrain.h"
#include "TileWorldSubsystem.h"
#include "WorldFillRules.h"
#include "WorldFillSettings.h"
#include "WorldFillSubsystem.h"

#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "PCGContext.h"
#include "PCGElement.h"
#include "PCGPin.h"

#define LOCTEXT_NAMESPACE "PCGWorldFillNodes"


namespace PCGWorldFillNodesPrivate
{
	// Reads the live tile world: game thread only, never cached.
	class FLiveWorldElement : public IPCGElement
	{
	public:
		virtual bool CanExecuteOnlyOnMainThread(FPCGContext* Context) const override { return true; }
		virtual bool IsCacheable(const UPCGSettings* InSettings) const override { return false; }
	};

	class FTilePointsElement : public FLiveWorldElement
	{
	protected:
		virtual bool ExecuteInternal(FPCGContext* Context) const override;
	};

	class FResourcePointsElement : public FLiveWorldElement
	{
	protected:
		virtual bool ExecuteInternal(FPCGContext* Context) const override;
	};

	class FDecorationPointsElement : public FLiveWorldElement
	{
	protected:
		virtual bool ExecuteInternal(FPCGContext* Context) const override;
	};

	FPCGPinProperties PointPin(const FName& InLabel)
	{
		return FPCGPinProperties(InLabel, FPCGDataTypeIdentifier(EPCGDataType::Point));
	}

	void AddOutput(FPCGContext& InContext, UPCGData* InData, const FName& InPin)
	{
		FPCGTaggedData& Output = InContext.OutputData.TaggedData.Emplace_GetRef();
		Output.Data = InData;
		Output.Pin = InPin;
	}

	const UTileWorldSubsystem* FindTileWorld(const FPCGContext& InContext)
	{
		const UWorld* World = PCGWorldFill::GetWorld(InContext);
		const auto* Tiles = World ? World->GetSubsystem<UTileWorldSubsystem>() : nullptr;
		return Tiles && Tiles->HasTiles() ? Tiles : nullptr;
	}

	int32 PointSeed(const FIntPoint& InTile, int32 InIndex = 0)
	{
		return static_cast<int32>(HashCombineFast(GetTypeHash(InTile), static_cast<uint32>(InIndex)));
	}

	// One resource as the spawner sees it.
	struct FResourcePoint
	{
		FTransform Transform;
		FSoftObjectPath Mesh;
		FSoftObjectPath Material;
		FName Type;
		int32 Variant = 0;
		int32 Seed = 0;
		float Wind = 0.f;
	};

	UPCGBasePointData* MakeResourcePoints(FPCGContext& InContext, TConstArrayView<FResourcePoint> InPoints)
	{
		UPCGBasePointData* Data = PCGWorldFill::NewPoints(InContext, InPoints.Num());
		auto* MeshAttribute = PCGWorldFill::MakeAttribute<FSoftObjectPath>(*Data, WorldFillAttributes::Mesh);
		auto* MaterialAttribute = PCGWorldFill::MakeAttribute<FSoftObjectPath>(*Data, WorldFillAttributes::Material);
		auto* TypeAttribute = PCGWorldFill::MakeAttribute<FName>(*Data, WorldFillAttributes::ResourceType);
		auto* VariantAttribute = PCGWorldFill::MakeAttribute<int32>(*Data, WorldFillAttributes::Variant);
		auto* WindAttribute = PCGWorldFill::MakeAttribute<float>(*Data, WorldFillAttributes::Wind);

		TPCGValueRange<FTransform> Transforms = Data->GetTransformValueRange(false);
		TPCGValueRange<int32> Seeds = Data->GetSeedValueRange(false);
		TPCGValueRange<int64> Entries = Data->GetMetadataEntryValueRange(false);
		for (int32 Index = 0; Index < InPoints.Num(); ++Index)
		{
			const FResourcePoint& Point = InPoints[Index];
			Transforms[Index] = Point.Transform;
			Seeds[Index] = Point.Seed;
			MeshAttribute->SetValue(Entries[Index], Point.Mesh);
			MaterialAttribute->SetValue(Entries[Index], Point.Material);
			TypeAttribute->SetValue(Entries[Index], Point.Type);
			VariantAttribute->SetValue(Entries[Index], Point.Variant);
			WindAttribute->SetValue(Entries[Index], Point.Wind);
		}
		return Data;
	}
}


// --- Tile Points ---

#if WITH_EDITOR
FText UPCGTilePointsSettings::GetDefaultNodeTitle() const
{
	return LOCTEXT("TilePointsTitle", "Tile Points");
}

FText UPCGTilePointsSettings::GetNodeTooltipText() const
{
	return LOCTEXT("TilePointsTooltip", "One point per tile of the cell, on its surface, with the tile's data as attributes.");
}
#endif

TArray<FPCGPinProperties> UPCGTilePointsSettings::OutputPinProperties() const
{
	return { PCGWorldFillNodesPrivate::PointPin(PCGPinConstants::DefaultOutputLabel) };
}

FPCGElementPtr UPCGTilePointsSettings::CreateElement() const
{
	return MakeShared<PCGWorldFillNodesPrivate::FTilePointsElement>();
}

bool PCGWorldFillNodesPrivate::FTilePointsElement::ExecuteInternal(FPCGContext* Context) const
{
	TRACE_CPUPROFILER_EVENT_SCOPE(FTilePointsElement::Execute);
	const auto* Settings = Context->GetInputSettings<UPCGTilePointsSettings>();
	const UTileWorldSubsystem* Tiles = FindTileWorld(*Context);
	if (!Settings || !Tiles) return true;

	const FTileGrid& Grid = Tiles->GetGrid();
	const FTileGridLayout& Layout = Tiles->GetLayout();
	const FIntRect Rect = WorldFillRules::TilesInBox(Layout, PCGWorldFill::GetBounds(*Context));

	TArray<WorldFillRules::FTileSample> Samples;
	Samples.Reserve(Rect.Area());
	for (int32 Y = Rect.Min.Y; Y < Rect.Max.Y; ++Y)
	{
		for (int32 X = Rect.Min.X; X < Rect.Max.X; ++X)
		{
			const FTileData& Tile = Grid.GetTile(FIntPoint(X, Y));
			if (!Tile.IsGenerated() || (Tile.IsWater() && !Settings->bIncludeWater)) continue;
			Samples.Add(WorldFillRules::SampleTile(Grid, FIntPoint(X, Y)));
		}
	}

	UPCGBasePointData* Data = PCGWorldFill::NewPoints(*Context, Samples.Num());
	Data->SetExtents(FVector(Layout.TileSize * 0.5, Layout.TileSize * 0.5, Layout.LevelHeight * 0.5));

	using namespace WorldFillAttributes;
	FPCGMetadataAttribute<int32>* Attributes[] = {
		PCGWorldFill::MakeAttribute<int32>(*Data, TileX), PCGWorldFill::MakeAttribute<int32>(*Data, TileY),
		PCGWorldFill::MakeAttribute<int32>(*Data, Type), PCGWorldFill::MakeAttribute<int32>(*Data, Biome),
		PCGWorldFill::MakeAttribute<int32>(*Data, Height), PCGWorldFill::MakeAttribute<int32>(*Data, Slope),
		PCGWorldFill::MakeAttribute<int32>(*Data, Fertility), PCGWorldFill::MakeAttribute<int32>(*Data, Moisture),
		PCGWorldFill::MakeAttribute<int32>(*Data, Flags), PCGWorldFill::MakeAttribute<int32>(*Data, WaterDistance),
		PCGWorldFill::MakeAttribute<int32>(*Data, RoadDistance),
	};

	TPCGValueRange<FTransform> Transforms = Data->GetTransformValueRange(false);
	TPCGValueRange<int32> Seeds = Data->GetSeedValueRange(false);
	TPCGValueRange<int64> Entries = Data->GetMetadataEntryValueRange(false);
	for (int32 Index = 0; Index < Samples.Num(); ++Index)
	{
		const WorldFillRules::FTileSample& Sample = Samples[Index];
		Transforms[Index] = FTransform(WorldFillRules::SurfacePoint(Layout, Sample.Tile, Sample.Data, 0.5, 0.5));
		Seeds[Index] = PointSeed(Sample.Tile);

		// In the order of Attributes above.
		const int32 Values[] = {
			Sample.Tile.X, Sample.Tile.Y, static_cast<int32>(Sample.Data.Type), static_cast<int32>(Sample.Data.Biome),
			Sample.Data.Height, Sample.Data.Slope, Sample.Data.Fertility, Sample.Data.Moisture, Sample.Data.Flags,
			Sample.WaterDistance, Sample.RoadDistance,
		};
		static_assert(UE_ARRAY_COUNT(Values) == UE_ARRAY_COUNT(Attributes));
		for (int32 Attribute = 0; Attribute < UE_ARRAY_COUNT(Attributes); ++Attribute)
		{
			Attributes[Attribute]->SetValue(Entries[Index], Values[Attribute]);
		}
	}

	AddOutput(*Context, Data, PCGPinConstants::DefaultOutputLabel);
	return true;
}


// --- Resource Points ---

const FName UPCGResourcePointsSettings::BlockingLabel = TEXT("Blocking");
const FName UPCGResourcePointsSettings::PassableLabel = TEXT("Passable");

#if WITH_EDITOR
FText UPCGResourcePointsSettings::GetDefaultNodeTitle() const
{
	return LOCTEXT("ResourcePointsTitle", "Resource Points");
}

FText UPCGResourcePointsSettings::GetNodeTooltipText() const
{
	return LOCTEXT("ResourcePointsTooltip", "One point per resource in the cell, with its mesh and placeholder material; blocking ones on their own pin.");
}
#endif

TArray<FPCGPinProperties> UPCGResourcePointsSettings::OutputPinProperties() const
{
	return { PCGWorldFillNodesPrivate::PointPin(BlockingLabel), PCGWorldFillNodesPrivate::PointPin(PassableLabel) };
}

FPCGElementPtr UPCGResourcePointsSettings::CreateElement() const
{
	return MakeShared<PCGWorldFillNodesPrivate::FResourcePointsElement>();
}

bool PCGWorldFillNodesPrivate::FResourcePointsElement::ExecuteInternal(FPCGContext* Context) const
{
	TRACE_CPUPROFILER_EVENT_SCOPE(FResourcePointsElement::Execute);
	UWorld* World = PCGWorldFill::GetWorld(*Context);
	const auto* Resources = World ? World->GetSubsystem<UResourceSubsystem>() : nullptr;
	auto* Fill = World ? World->GetSubsystem<UWorldFillSubsystem>() : nullptr;
	const UTileWorldSubsystem* Tiles = FindTileWorld(*Context);
	if (!Resources || !Fill || !Tiles || Resources->NumResources() == 0) return true;

	const FTileGrid& Grid = Tiles->GetGrid();
	const FTileGridLayout& Layout = Tiles->GetLayout();
	const FIntRect Rect = WorldFillRules::TilesInBox(Layout, PCGWorldFill::GetBounds(*Context));

	TArray<FResourcePoint> Blocking;
	TArray<FResourcePoint> Passable;
	for (int32 Y = Rect.Min.Y; Y < Rect.Max.Y; ++Y)
	{
		for (int32 X = Rect.Min.X; X < Rect.Max.X; ++X)
		{
			const FIntPoint Tile(X, Y);
			const FTileResource* Resource = Resources->FindResource(Tile);
			if (!Resource || !Resource->Type) continue;

			const FResourceLook Look = Fill->GetResourceLook(*Resource->Type, Resource->Variant);
			if (!Look.Mesh) continue;

			FResourcePoint& Point = (Resource->Type->bBlocksMovement ? Blocking : Passable).AddDefaulted_GetRef();
			Point.Transform = ResourceLooks::MakeInstanceTransform(Layout, Grid.GetTile(Tile), *Resource, Look.Mesh->GetBoundingBox(), Look.BaseScale);
			Point.Mesh = FSoftObjectPath(Look.Mesh);
			Point.Material = Look.Material ? FSoftObjectPath(Look.Material) : FSoftObjectPath();
			Point.Type = Resource->Type->GetResourceId();
			Point.Variant = Resource->Variant;
			Point.Seed = Resource->Seed;
			// Placeholder shapes have no sway in their material, so only real meshes pass it on.
			Point.Wind = Look.Material ? 0.f : Resource->Type->WindResponse;
		}
	}

	AddOutput(*Context, MakeResourcePoints(*Context, Blocking), UPCGResourcePointsSettings::BlockingLabel);
	AddOutput(*Context, MakeResourcePoints(*Context, Passable), UPCGResourcePointsSettings::PassableLabel);
	return true;
}


// --- Decoration Points ---

#if WITH_EDITOR
FText UPCGDecorationPointsSettings::GetDefaultNodeTitle() const
{
	return LOCTEXT("DecorationPointsTitle", "Decoration Points");
}

FText UPCGDecorationPointsSettings::GetNodeTooltipText() const
{
	return LOCTEXT("DecorationPointsTooltip", "Scatters a decoration set over tile points: grass, flowers, reeds, pebbles.");
}
#endif

const UDecorationSet* UPCGDecorationPointsSettings::LoadDecorationSet() const
{
	if (!DecorationSet.IsNull()) return DecorationSet.LoadSynchronous();
	return GetDefault<UWorldFillSettings>()->DecorationSet.LoadSynchronous();
}

TArray<FPCGPinProperties> UPCGDecorationPointsSettings::InputPinProperties() const
{
	FPCGPinProperties Pin = PCGWorldFillNodesPrivate::PointPin(PCGPinConstants::DefaultInputLabel);
	Pin.SetRequiredPin();
	return { Pin };
}

TArray<FPCGPinProperties> UPCGDecorationPointsSettings::OutputPinProperties() const
{
	return { PCGWorldFillNodesPrivate::PointPin(PCGPinConstants::DefaultOutputLabel) };
}

FPCGElementPtr UPCGDecorationPointsSettings::CreateElement() const
{
	return MakeShared<PCGWorldFillNodesPrivate::FDecorationPointsElement>();
}

bool PCGWorldFillNodesPrivate::FDecorationPointsElement::ExecuteInternal(FPCGContext* Context) const
{
	TRACE_CPUPROFILER_EVENT_SCOPE(FDecorationPointsElement::Execute);
	const auto* Settings = Context->GetInputSettings<UPCGDecorationPointsSettings>();
	const UDecorationSet* Set = Settings ? Settings->LoadDecorationSet() : nullptr;
	const UTileWorldSubsystem* Tiles = FindTileWorld(*Context);
	if (!Set || Set->Layers.IsEmpty() || !Tiles) return true;

	const FTileGrid& Grid = Tiles->GetGrid();
	const FTileGridLayout& Layout = Tiles->GetLayout();
	const bool bSmoothTerrain = UTerrainSettings::UseSmoothTerrain();
	const FTileTerrainShape& TerrainShape = GetDefault<UTerrainSettings>()->Shape;

	TArray<WorldFillRules::FDecorationInstance> Instances;
	for (const FPCGTaggedData& Input : Context->InputData.GetInputsByPin(PCGPinConstants::DefaultInputLabel))
	{
		const auto* Points = Cast<UPCGBasePointData>(Input.Data);
		if (!Points) continue;

		const UPCGMetadata* Metadata = Points->ConstMetadata();
		const auto Find = [Metadata](FName InName) { return Metadata ? Metadata->GetConstTypedAttribute<int32>(InName) : nullptr; };
		const FPCGMetadataAttribute<int32>* TileXAttribute = Find(WorldFillAttributes::TileX);
		const FPCGMetadataAttribute<int32>* TileYAttribute = Find(WorldFillAttributes::TileY);
		if (!TileXAttribute || !TileYAttribute)
		{
			PCGE_LOG(Warning, GraphAndLog, LOCTEXT("NoTileAttributes", "Decoration Points needs TileX and TileY attributes: connect Tile Points."));
			continue;
		}

		// The tile's data comes from the grid; the distances from the points when Tile Points measured
		// them already, so they are not scanned for twice.
		const FPCGMetadataAttribute<int32>* WaterAttribute = Find(WorldFillAttributes::WaterDistance);
		const FPCGMetadataAttribute<int32>* RoadAttribute = Find(WorldFillAttributes::RoadDistance);

		const TConstPCGValueRange<int64> Entries = Points->GetConstMetadataEntryValueRange();
		for (int32 Index = 0; Index < Points->GetNumPoints(); ++Index)
		{
			const FIntPoint Tile(TileXAttribute->GetValueFromItemKey(Entries[Index]), TileYAttribute->GetValueFromItemKey(Entries[Index]));
			if (!Grid.Contains(Tile)) continue;

			WorldFillRules::FTileSample Sample;
			if (WaterAttribute && RoadAttribute)
			{
				Sample.Tile = Tile;
				Sample.Data = Grid.GetTile(Tile);
				Sample.WaterDistance = WaterAttribute->GetValueFromItemKey(Entries[Index]);
				Sample.RoadDistance = RoadAttribute->GetValueFromItemKey(Entries[Index]);
			}
			else
			{
				Sample = WorldFillRules::SampleTile(Grid, Tile);
			}

			const int32 FirstNew = Instances.Num();
			WorldFillRules::Scatter(Set->Layers, Layout, Sample, Instances);

			// The smooth terrain rounds the tile's rim, so anything off its centre stands on the terrain
			// rather than on the tile's flat level.
			if (bSmoothTerrain)
			{
				for (int32 New = FirstNew; New < Instances.Num(); ++New)
				{
					FVector Location = Instances[New].Transform.GetLocation();
					Location.Z = TileTerrain::GetSurfaceZ(Grid, TerrainShape, FVector2D(Location));
					Instances[New].Transform.SetLocation(Location);
				}
			}
		}
	}

	UPCGBasePointData* Data = PCGWorldFill::NewPoints(*Context, Instances.Num());
	auto* MeshAttribute = PCGWorldFill::MakeAttribute<FSoftObjectPath>(*Data, WorldFillAttributes::Mesh);
	auto* LayerAttribute = PCGWorldFill::MakeAttribute<FName>(*Data, WorldFillAttributes::Layer);
	auto* WindAttribute = PCGWorldFill::MakeAttribute<float>(*Data, WorldFillAttributes::Wind);

	TPCGValueRange<FTransform> Transforms = Data->GetTransformValueRange(false);
	TPCGValueRange<int32> Seeds = Data->GetSeedValueRange(false);
	TPCGValueRange<int64> Entries = Data->GetMetadataEntryValueRange(false);
	for (int32 Index = 0; Index < Instances.Num(); ++Index)
	{
		const WorldFillRules::FDecorationInstance& Instance = Instances[Index];
		const FDecorationLayer& Layer = Set->Layers[Instance.Layer];
		Transforms[Index] = Instance.Transform;
		Seeds[Index] = PointSeed(Layout.WorldToTile(Instance.Transform.GetLocation()), Index);
		MeshAttribute->SetValue(Entries[Index], Layer.Meshes[Instance.Mesh].ToSoftObjectPath());
		LayerAttribute->SetValue(Entries[Index], Layer.Id);
		WindAttribute->SetValue(Entries[Index], Layer.WindResponse);
	}

	AddOutput(*Context, Data, PCGPinConstants::DefaultOutputLabel);
	return true;
}

#undef LOCTEXT_NAMESPACE
