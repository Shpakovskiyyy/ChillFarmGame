#include "PCGWorldFillNodes.h"

#include "DecorationSet.h"
#include "PCGWorldFillCommon.h"
#include "RegionLooks.h"
#include "RegionRules.h"
#include "ResourceLook.h"
#include "ResourceSubsystem.h"
#include "TerrainSettings.h"
#include "TileTerrain.h"
#include "TileVisualGrid.h"
#include "TileWorldSubsystem.h"
#include "WorldFillRules.h"
#include "WorldFillSettings.h"
#include "WorldFillSubsystem.h"

#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"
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

	// Where scattering has got to: it takes longer than PCG's share of a frame.
	struct FDecorationPointsContext : public FPCGContext
	{
		TArray<WorldFillRules::FDecorationInstance> Instances;
		TileTerrain::FSurfacePatch Surface;
		int32 NextInput = 0;
		int32 NextPoint = 0;
	};

	class FDecorationPointsElement : public FLiveWorldElement
	{
	public:
		virtual FPCGContext* CreateContext() override { return new FDecorationPointsContext(); }

	protected:
		virtual bool ExecuteInternal(FPCGContext* Context) const override;
	};

	FPCGPinProperties PointPin(const FName& InLabel)
	{
		return FPCGPinProperties(InLabel, FPCGDataTypeIdentifier(EPCGDataType::Point));
	}

	void AddOutput(FPCGContext& InContext, UPCGData* InData, const FName& InPin)
	{
		auto& Output = InContext.OutputData.TaggedData.Emplace_GetRef();
		Output.Data = InData;
		Output.Pin = InPin;
	}

	const UTileWorldSubsystem* FindTileWorld(const FPCGContext& InContext)
	{
		const auto* World = PCGWorldFill::GetWorld(InContext);
		const auto* Tiles = World ? World->GetSubsystem<UTileWorldSubsystem>() : nullptr;
		return Tiles && Tiles->HasTiles() ? Tiles : nullptr;
	}

	// The regions of the drawn map, null without them.
	TSharedPtr<const RegionRules::FLayout> FindRegions(UWorld* InWorld)
	{
		if (!InWorld) return nullptr;
		for (TActorIterator<ATileVisualGrid> It(InWorld); It; ++It) return It->GetRegionLayout();
		return nullptr;
	}

	// The override for a mesh's first material in the region that dresses this instance.
	FSoftObjectPath RegionMaterial(const FRegionSettings& InProfile, const UStaticMesh* InMesh, uint32 InSeed)
	{
		const auto* Source = InMesh ? InMesh->GetMaterial(0) : nullptr;
		return Source ? RegionLooks::Material(InProfile, FSoftObjectPath(Source), InSeed) : FSoftObjectPath();
	}

	// Sets a boulder into the ground: down to the lowest ground under its footprint and a little further,
	// so no edge floats on a slope.
	void Sink(const FTileGrid& InGrid, const FTileTerrainShape& InShape, FTransform& InOutTransform, const FBox& InBounds)
	{
		const auto Size = InBounds.GetSize() * InOutTransform.GetScale3D();
		const auto Centre = InOutTransform.TransformPosition(FVector(InBounds.GetCenter().X, InBounds.GetCenter().Y, InBounds.Min.Z));
		constexpr double FootprintShare = 0.35, SunkShare = 0.1, DeepestShare = 0.35;
		const auto Reach = FootprintShare * FMath::Max(Size.X, Size.Y);
		auto Lowest = TileTerrain::GetSurfaceZ(InGrid, InShape, FVector2D(Centre));
		for (const auto& Offset : { FVector2D(Reach, 0.0), FVector2D(-Reach, 0.0), FVector2D(0.0, Reach), FVector2D(0.0, -Reach) })
		{
			Lowest = FMath::Min(Lowest, TileTerrain::GetSurfaceZ(InGrid, InShape, FVector2D(Centre) + Offset));
		}
		const auto Base = FMath::Max(FMath::Min(Lowest, Centre.Z) - SunkShare * Size.Z, Centre.Z - DeepestShare * Size.Z);
		InOutTransform.AddToTranslation(FVector(0.0, 0.0, Base - Centre.Z));
	}

	int32 PointSeed(const FIntPoint& InTile, int32 InIndex = 0)
	{
		return static_cast<int32>(HashCombineFast(GetTypeHash(InTile), static_cast<uint32>(InIndex)));
	}

	// The rows of a cell whose heights are worked out together: a few, so that one strip fits in a frame.
	FIntRect SurfaceStrip(const FIntRect& InCellTiles, int32 InTileY)
	{
		constexpr int32 StripRows = 4;
		const int32 First = InCellTiles.Min.Y + (InTileY - InCellTiles.Min.Y) / StripRows * StripRows;
		return FIntRect(InCellTiles.Min.X, First, InCellTiles.Max.X, FMath::Min(First + StripRows, InCellTiles.Max.Y));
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
		auto* Data = PCGWorldFill::NewPoints(InContext, InPoints.Num());
		auto* MeshAttribute = PCGWorldFill::MakeAttribute<FSoftObjectPath>(*Data, WorldFillAttributes::Mesh);
		auto* MaterialAttribute = PCGWorldFill::MakeAttribute<FSoftObjectPath>(*Data, WorldFillAttributes::Material);
		auto* TypeAttribute = PCGWorldFill::MakeAttribute<FName>(*Data, WorldFillAttributes::ResourceType);
		auto* VariantAttribute = PCGWorldFill::MakeAttribute<int32>(*Data, WorldFillAttributes::Variant);
		auto* WindAttribute = PCGWorldFill::MakeAttribute<float>(*Data, WorldFillAttributes::Wind);

		auto Transforms = Data->GetTransformValueRange(false);
		auto Seeds = Data->GetSeedValueRange(false);
		auto Entries = Data->GetMetadataEntryValueRange(false);
		for (int32 Index = 0; Index < InPoints.Num(); ++Index)
		{
			const auto& Point = InPoints[Index];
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
	const auto* Tiles = FindTileWorld(*Context);
	if (!Settings || !Tiles) return true;

	const auto& Grid = Tiles->GetGrid();
	const auto& Layout = Tiles->GetLayout();
	const auto Rect = WorldFillRules::TilesInBox(Layout, PCGWorldFill::GetBounds(*Context));

	TArray<WorldFillRules::FTileSample> Samples;
	Samples.Reserve(Rect.Area());
	for (int32 Y = Rect.Min.Y; Y < Rect.Max.Y; ++Y)
	{
		for (int32 X = Rect.Min.X; X < Rect.Max.X; ++X)
		{
			const auto& Tile = Grid.GetTile(FIntPoint(X, Y));
			if (!Tile.IsGenerated() || (Tile.IsWater() && !Settings->bIncludeWater)) continue;
			Samples.Add(WorldFillRules::SampleTile(Grid, FIntPoint(X, Y)));
		}
	}

	auto* Data = PCGWorldFill::NewPoints(*Context, Samples.Num());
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

	auto Transforms = Data->GetTransformValueRange(false);
	auto Seeds = Data->GetSeedValueRange(false);
	auto Entries = Data->GetMetadataEntryValueRange(false);
	for (int32 Index = 0; Index < Samples.Num(); ++Index)
	{
		const auto& Sample = Samples[Index];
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
	auto* World = PCGWorldFill::GetWorld(*Context);
	const auto* Resources = World ? World->GetSubsystem<UResourceSubsystem>() : nullptr;
	auto* Fill = World ? World->GetSubsystem<UWorldFillSubsystem>() : nullptr;
	const auto* Tiles = FindTileWorld(*Context);
	if (!Resources || !Fill || !Tiles || Resources->NumResources() == 0) return true;

	const auto& Grid = Tiles->GetGrid();
	const auto& Layout = Tiles->GetLayout();
	const auto Rect = WorldFillRules::TilesInBox(Layout, PCGWorldFill::GetBounds(*Context));
	const auto Regions = FindRegions(World);
	const auto bSmoothTerrain = UTerrainSettings::UseSmoothTerrain();
	const auto& TerrainShape = GetDefault<UTerrainSettings>()->Shape;

	TArray<FResourcePoint> Blocking;
	TArray<FResourcePoint> Passable;
	for (int32 Y = Rect.Min.Y; Y < Rect.Max.Y; ++Y)
	{
		for (int32 X = Rect.Min.X; X < Rect.Max.X; ++X)
		{
			const FIntPoint Tile(X, Y);
			const auto* Resource = Resources->FindResource(Tile);
			if (!Resource || !Resource->Type) continue;

			const auto Look = Fill->GetResourceLook(*Resource->Type, Resource->Variant);
			if (!Look.Mesh) continue;

			auto& Point = (Resource->Type->bBlocksMovement ? Blocking : Passable).AddDefaulted_GetRef();
			Point.Transform = ResourceLooks::MakeInstanceTransform(Layout, Grid.GetTile(Tile), *Resource, Look.Mesh->GetBoundingBox(), Look.BaseScale);
			Point.Mesh = FSoftObjectPath(Look.Mesh);
			Point.Material = Look.Material ? FSoftObjectPath(Look.Material) : FSoftObjectPath();
			Point.Type = Resource->Type->GetResourceId();
			Point.Variant = Resource->Variant;
			Point.Seed = Resource->Seed;
			// Placeholder shapes have no sway in their material, so only real meshes pass it on.
			Point.Wind = Look.Material ? 0.f : Resource->Type->WindResponse;

			if (!Regions) continue;
			const auto Seed = static_cast<uint32>(Resource->Seed);
			const auto& Profile = RegionLooks::Pick(*Regions, Tile, Seed);
			const auto* Rock = RegionLooks::Rock(Profile, FSoftObjectPath(Look.Mesh), Grid.GetTile(Tile).Height,
				RegionLooks::IsNearWater(Grid, Tile), Seed);
			if (const auto* Mesh = Rock ? Rock->Mesh.LoadSynchronous() : nullptr)
			{
				const auto Bounds = Mesh->GetBoundingBox();
				const auto Scale = Look.BaseScale * RegionLooks::RockScale(Look.Mesh->GetBoundingBox(), Bounds, Seed);
				Point.Transform = ResourceLooks::MakeInstanceTransform(Layout, Grid.GetTile(Tile), *Resource, Bounds, Scale);
				if (bSmoothTerrain) Sink(Grid, TerrainShape, Point.Transform, Bounds);
				Point.Mesh = FSoftObjectPath(Mesh);
				Point.Material = Rock->Material.ToSoftObjectPath();
				continue;
			}
			const auto Swap = RegionMaterial(Profile, Look.Mesh, Seed);
			if (!Swap.IsNull()) Point.Material = Swap;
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
	auto Pin = PCGWorldFillNodesPrivate::PointPin(PCGPinConstants::DefaultInputLabel);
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
	const auto* Set = Settings ? Settings->LoadDecorationSet() : nullptr;
	const auto* Tiles = FindTileWorld(*Context);
	if (!Set || Set->Layers.IsEmpty() || !Tiles) return true;

	const auto& Grid = Tiles->GetGrid();
	const auto& Layout = Tiles->GetLayout();
	const auto bSmoothTerrain = UTerrainSettings::UseSmoothTerrain();
	const auto& TerrainShape = GetDefault<UTerrainSettings>()->Shape;

	const auto CellTiles = WorldFillRules::TilesInBox(Layout, PCGWorldFill::GetBounds(*Context));

	auto& Work = *static_cast<FDecorationPointsContext*>(Context);
	auto& Instances = Work.Instances;
	// The ground may have changed since the last slice.
	Work.Surface = {};
	const auto Inputs = Context->InputData.GetInputsByPin(PCGPinConstants::DefaultInputLabel);
	for (; Work.NextInput < Inputs.Num(); ++Work.NextInput, Work.NextPoint = 0)
	{
		const auto& Input = Inputs[Work.NextInput];
		const auto* Points = Cast<UPCGBasePointData>(Input.Data);
		if (!Points) continue;

		const auto* Metadata = Points->ConstMetadata();
		const auto Find = [Metadata](FName InName) { return Metadata ? Metadata->GetConstTypedAttribute<int32>(InName) : nullptr; };
		const auto* TileXAttribute = Find(WorldFillAttributes::TileX);
		const auto* TileYAttribute = Find(WorldFillAttributes::TileY);
		if (!TileXAttribute || !TileYAttribute)
		{
			PCGE_LOG(Warning, GraphAndLog, LOCTEXT("NoTileAttributes", "Decoration Points needs TileX and TileY attributes: connect Tile Points."));
			continue;
		}

		// The tile's data comes from the grid; the distances from the points when Tile Points measured
		// them already, so they are not scanned for twice.
		const auto* WaterAttribute = Find(WorldFillAttributes::WaterDistance);
		const auto* RoadAttribute = Find(WorldFillAttributes::RoadDistance);

		const auto Entries = Points->GetConstMetadataEntryValueRange();
		while (Work.NextPoint < Points->GetNumPoints())
		{
			const int32 Index = Work.NextPoint++;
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
			if (bSmoothTerrain && Instances.Num() > FirstNew)
			{
				const auto bInCell = CellTiles.Contains(Tile);
				if (bInCell && !Work.Surface.Contains(Tile)) Work.Surface = TileTerrain::FSurfacePatch(Grid, TerrainShape, SurfaceStrip(CellTiles, Tile.Y));
				for (int32 New = FirstNew; New < Instances.Num(); ++New)
				{
					auto Location = Instances[New].Transform.GetLocation();
					Location.Z = bInCell ? Work.Surface.GetZ(FVector2D(Location)) : TileTerrain::GetSurfaceZ(Grid, TerrainShape, FVector2D(Location));
					Instances[New].Transform.SetLocation(Location);
				}
			}

			// PCG calls again, next frame if need be, until this returns true.
			if (Context->ShouldStop()) return false;
		}
	}

	// The set may have been edited between slices.
	const auto* Fill = Tiles->GetWorld()->GetSubsystem<UWorldFillSubsystem>();
	const auto* Ceiling = Fill && Fill->GetCoverCeiling() ? &Fill->GetCoverCeiling() : nullptr;
	Instances.RemoveAll([Set, Ceiling](const auto& Instance)
	{
		if (!Set->Layers.IsValidIndex(Instance.Layer) || !Set->Layers[Instance.Layer].Meshes.IsValidIndex(Instance.Mesh)) return true;
		if (!Ceiling) return false;

		const auto Location = Instance.Transform.GetLocation();
		const auto Highest = (*Ceiling)(FVector2D(Location));
		const auto* Mesh = Highest ? Set->Layers[Instance.Layer].Meshes[Instance.Mesh].LoadSynchronous() : nullptr;
		return Mesh && Location.Z + Mesh->GetBoundingBox().Max.Z * Instance.Transform.GetScale3D().Z > *Highest;
	});
	const auto Regions = FindRegions(PCGWorldFill::GetWorld(*Context));
	if (Regions)
	{
		Instances.RemoveAll([&](const auto& Instance)
		{
			const auto Location = Instance.Transform.GetLocation();
			const auto Seed = GetTypeHash(FIntPoint(FMath::RoundToInt32(Location.X), FMath::RoundToInt32(Location.Y)));
			return !RegionLooks::Grows(RegionLooks::Pick(*Regions, Layout.WorldToTile(Location), Seed), Seed);
		});
	}
	auto* Data = PCGWorldFill::NewPoints(*Context, Instances.Num());
	auto* MeshAttribute = PCGWorldFill::MakeAttribute<FSoftObjectPath>(*Data, WorldFillAttributes::Mesh);
	auto* LayerAttribute = PCGWorldFill::MakeAttribute<FName>(*Data, WorldFillAttributes::Layer);
	auto* WindAttribute = PCGWorldFill::MakeAttribute<float>(*Data, WorldFillAttributes::Wind);
	auto* MaterialAttribute = PCGWorldFill::MakeAttribute<FSoftObjectPath>(*Data, WorldFillAttributes::Material);

	auto Transforms = Data->GetTransformValueRange(false);
	auto Seeds = Data->GetSeedValueRange(false);
	auto Entries = Data->GetMetadataEntryValueRange(false);
	for (int32 Index = 0; Index < Instances.Num(); ++Index)
	{
		const auto& Instance = Instances[Index];
		const auto& Layer = Set->Layers[Instance.Layer];
		Transforms[Index] = Instance.Transform;
		Seeds[Index] = PointSeed(Layout.WorldToTile(Instance.Transform.GetLocation()), Index);
		MeshAttribute->SetValue(Entries[Index], Layer.Meshes[Instance.Mesh].ToSoftObjectPath());
		LayerAttribute->SetValue(Entries[Index], Layer.Id);
		WindAttribute->SetValue(Entries[Index], Layer.WindResponse);
		if (!Regions) continue;

		// Seeded by the spot, so a tuft keeps its colour when its cell is scattered again.
		const auto Location = Instance.Transform.GetLocation();
		const auto Seed = GetTypeHash(FIntPoint(FMath::RoundToInt32(Location.X), FMath::RoundToInt32(Location.Y)));
		const auto& Profile = RegionLooks::Pick(*Regions, Layout.WorldToTile(Location), Seed);
		const auto* Mesh = Layer.Meshes[Instance.Mesh].LoadSynchronous();
		MaterialAttribute->SetValue(Entries[Index], RegionMaterial(Profile, Mesh, Seed));
	}

	AddOutput(*Context, Data, PCGPinConstants::DefaultOutputLabel);
	return true;
}

#undef LOCTEXT_NAMESPACE
