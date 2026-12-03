// Specs for world filling (WorldFilling.md): what the PCG nodes read from a tile, where decoration
// goes on a tile and the same decoration for the same map, which tile changes regenerate decoration,
// and the graphs the world fill actor builds.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "DecorationSet.h"
#include "PCGWorldFillNodes.h"
#include "WorldFillActor.h"
#include "WorldFillRules.h"
#include "WorldFillSubsystem.h"

#include "Elements/PCGStaticMeshSpawner.h"
#include "InstanceDataPackers/PCGInstanceDataPackerByAttribute.h"
#include "MeshSelectors/PCGMeshSelectorByAttribute.h"
#include "PCGGraph.h"
#include "PCGNode.h"

using namespace TileTestUtils;

namespace WorldFillSpecPrivate
{
	// A layer that grows on grass in the plains, with one placeholder mesh.
	FDecorationLayer MakeLayer(const TCHAR* InId, float InDensity)
	{
		FDecorationLayer Layer;
		Layer.Id = InId;
		Layer.Density.Add(EBiomeType::Plains, InDensity);
		Layer.Meshes.Add(TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Engine/BasicShapes/Cube.Cube"))));
		return Layer;
	}

	WorldFillRules::FTileSample MakeSample(const FIntPoint& InTile, ETileType InType = ETileType::Grass)
	{
		WorldFillRules::FTileSample Sample;
		Sample.Tile = InTile;
		Sample.Data.Type = InType;
		Sample.Data.Biome = EBiomeType::Plains;
		Sample.Data.Fertility = 50;
		Sample.Data.Moisture = 50;
		return Sample;
	}

	int32 CountNodes(const UPCGGraph& InGraph, const UClass* InSettingsClass)
	{
		int32 Count = 0;
		for (const UPCGNode* Node : InGraph.GetNodes())
		{
			if (Node && Node->GetSettings() && Node->GetSettings()->IsA(InSettingsClass)) ++Count;
		}
		return Count;
	}

	// The spawner packs exactly the Wind attribute, so it lands in custom data 0 where M_ToonProp reads it.
	bool PacksWind(const UPCGStaticMeshSpawnerSettings& InSpawner)
	{
		const auto* Packer = Cast<UPCGInstanceDataPackerByAttribute>(InSpawner.InstanceDataPackerParameters);
		return Packer && Packer->AttributeSelectors.Num() == 1 && Packer->AttributeSelectors[0].GetAttributeName() == FName(TEXT("Wind"));
	}
}

BEGIN_DEFINE_SPEC(FWorldFillSpec, "ChillFarmGame.TileWorld.WorldFill", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FWorldFillSpec)

void FWorldFillSpec::Define()
{
	using namespace WorldFillSpecPrivate;

	Describe("WorldFillRules::TilesInBox", [this]()
	{
		It("takes the tiles whose centres are inside, so neighbouring cells share none", [this]()
		{
			const FTileGridLayout Layout = MakeLayout(8, 8);
			const FIntRect Left = WorldFillRules::TilesInBox(Layout, FBox(FVector(0.0, 0.0, -10.0), FVector(400.0, 400.0, 10.0)));
			const FIntRect Right = WorldFillRules::TilesInBox(Layout, FBox(FVector(400.0, 0.0, -10.0), FVector(800.0, 400.0, 10.0)));
			TestEq(*this, TEXT("Left min"), Left.Min, FIntPoint(0, 0));
			TestEq(*this, TEXT("Left max"), Left.Max, FIntPoint(4, 4));
			TestEq(*this, TEXT("Right starts where left ends"), Right.Min, FIntPoint(4, 0));
			TestEq(*this, TEXT("Right max"), Right.Max, FIntPoint(8, 4));
		});

		It("clamps to the grid and is empty off the map", [this]()
		{
			const FTileGridLayout Layout = MakeLayout(8, 8, FVector(1000.0, 0.0, 0.0));
			const FIntRect Partly = WorldFillRules::TilesInBox(Layout, FBox(FVector(500.0, -500.0, 0.0), FVector(1150.0, 120.0, 0.0)));
			TestEq(*this, TEXT("Partly min"), Partly.Min, FIntPoint(0, 0));
			TestEq(*this, TEXT("Partly max (centres at 1050 and 50 are in, 1150 and 150 are not)"), Partly.Max, FIntPoint(1, 1));
			const FIntRect Off = WorldFillRules::TilesInBox(Layout, FBox(FVector(-5000.0), FVector(-4000.0)));
			TestEq(*this, TEXT("Off the map"), Off.Area(), 0);
		});
	});

	Describe("WorldFillRules::NeighbourDistance and SampleTile", [this]()
	{
		It("counts rings to water and roads, diagonals as 1, far past the limit", [this]()
		{
			const FTileGrid Grid = MakeGrid({
				TEXT("WGGGGGGG"),
				TEXT("GGGGGGGG"),
				TEXT("GGGGGGGG"),
				TEXT("GGGGGGGP"),
			});
			const WorldFillRules::FTileSample Diagonal = WorldFillRules::SampleTile(Grid, FIntPoint(1, 1));
			TestEq(*this, TEXT("Diagonal to water"), Diagonal.WaterDistance, 1);
			TestEq(*this, TEXT("Road six away is far"), Diagonal.RoadDistance, WorldFillRules::FarDistance);
			TestEq(*this, TEXT("Water itself"), WorldFillRules::SampleTile(Grid, FIntPoint(0, 0)).WaterDistance, 0);
			TestEq(*this, TEXT("Three rings to water"), WorldFillRules::SampleTile(Grid, FIntPoint(3, 2)).WaterDistance, 3);
			TestEq(*this, TEXT("Next to the road"), WorldFillRules::SampleTile(Grid, FIntPoint(6, 2)).RoadDistance, 1);
			TestEq(*this, TEXT("Data copied"), WorldFillRules::SampleTile(Grid, FIntPoint(7, 3)).Data.Type, ETileType::Road);
		});
	});

	Describe("WorldFillRules::SurfacePoint", [this]()
	{
		It("is on the tile's level when flat and follows a slope between its corners", [this]()
		{
			const FTileGridLayout Layout = MakeLayout(4, 4);
			FTileData Flat;
			Flat.Type = ETileType::Grass;
			Flat.Height = 2;
			const FVector Centre = WorldFillRules::SurfacePoint(Layout, FIntPoint(1, 1), Flat, 0.5, 0.5);
			TestTrue(TEXT("Flat centre"), Centre.Equals(Layout.TileCenter(FIntPoint(1, 1), 2), 0.01));

			// Rises towards the east: the two eastern corners are a level up.
			FTileData Slope = Flat;
			Slope.Slope = Corners(ETileCorner::NorthEast | ETileCorner::SouthEast);
			TestEqual(TEXT("West edge"), WorldFillRules::SurfaceLevels(Slope, 0.0, 0.3), 0.0, 1e-6);
			TestEqual(TEXT("East edge"), WorldFillRules::SurfaceLevels(Slope, 1.0, 0.7), 1.0, 1e-6);
			TestEqual(TEXT("Halfway"), WorldFillRules::SurfaceLevels(Slope, 0.5, 0.5), 0.5, 1e-6);
			const FVector Up = WorldFillRules::SurfacePoint(Layout, FIntPoint(1, 1), Slope, 0.75, 0.5);
			TestEqual(TEXT("Height three quarters up"), Up.Z, Layout.LevelToZ(2) + 0.75 * Layout.LevelHeight, 0.01);
			TestEqual(TEXT("X across the tile"), Up.X, 175.0, 0.01);
		});
	});

	Describe("WorldFillRules::CanGrow", [this]()
	{
		It("follows the layer's surfaces, slopes, occupied tiles, soil and distances", [this]()
		{
			FDecorationLayer Layer = MakeLayer(TEXT("Grass"), 1.f);
			const WorldFillRules::FTileSample Grass = MakeSample(FIntPoint(0, 0));
			TestTrue(TEXT("Plain grass"), WorldFillRules::CanGrow(Layer, Grass));
			TestFalse(TEXT("Not on dirt unless listed"), WorldFillRules::CanGrow(Layer, MakeSample(FIntPoint(0, 0), ETileType::Dirt)));

			Layer.AllowedTiles.Add(ETileType::Water);
			TestFalse(TEXT("Never on water"), WorldFillRules::CanGrow(Layer, MakeSample(FIntPoint(0, 0), ETileType::Water)));

			WorldFillRules::FTileSample Sloped = Grass;
			Sloped.Data.Slope = Corners(ETileCorner::NorthWest);
			TestFalse(TEXT("Not on slopes"), WorldFillRules::CanGrow(Layer, Sloped));
			Layer.bAllowSlopes = true;
			TestTrue(TEXT("Slopes allowed"), WorldFillRules::CanGrow(Layer, Sloped));

			WorldFillRules::FTileSample Occupied = Grass;
			Occupied.Data.Flags = static_cast<uint8>(ETileFlags::Occupied);
			TestFalse(TEXT("Not under a tree"), WorldFillRules::CanGrow(Layer, Occupied));
			Layer.bAllowOccupied = true;
			TestTrue(TEXT("Under a tree allowed"), WorldFillRules::CanGrow(Layer, Occupied));

			Layer.MinFertility = 60;
			TestFalse(TEXT("Soil too poor"), WorldFillRules::CanGrow(Layer, Grass));
			Layer.MinFertility = 0;

			// Reeds: only on the bank.
			Layer.MaxWaterDistance = 1;
			WorldFillRules::FTileSample Bank = Grass;
			Bank.WaterDistance = 1;
			TestTrue(TEXT("On the bank"), WorldFillRules::CanGrow(Layer, Bank));
			TestFalse(TEXT("Far from water"), WorldFillRules::CanGrow(Layer, Grass));

			// Pebbles: near roads.
			Layer.MaxWaterDistance = 0;
			Layer.MaxRoadDistance = 2;
			WorldFillRules::FTileSample Roadside = Grass;
			Roadside.RoadDistance = 2;
			TestTrue(TEXT("Beside the road"), WorldFillRules::CanGrow(Layer, Roadside));
			TestFalse(TEXT("Away from roads"), WorldFillRules::CanGrow(Layer, Grass));
		});
	});

	Describe("WorldFillRules::Scatter", [this]()
	{
		It("gives the same decoration for the same tile and other spots elsewhere", [this]()
		{
			const FTileGridLayout Layout = MakeLayout(64, 64);
			const TArray<FDecorationLayer> Layers = { MakeLayer(TEXT("Grass"), 3.f) };

			TArray<WorldFillRules::FDecorationInstance> A, Again, Other;
			WorldFillRules::Scatter(Layers, Layout, MakeSample(FIntPoint(5, 7)), A);
			WorldFillRules::Scatter(Layers, Layout, MakeSample(FIntPoint(5, 7)), Again);
			WorldFillRules::Scatter(Layers, Layout, MakeSample(FIntPoint(6, 7)), Other);

			TestEq(*this, TEXT("Whole density, exact count"), A.Num(), 3);
			if (A.Num() != Again.Num() || Other.IsEmpty()) return;
			for (int32 Index = 0; Index < A.Num(); ++Index)
			{
				TestTrue(TEXT("Same transform"), A[Index].Transform.Equals(Again[Index].Transform));
			}
			// Where in its tile each lands.
			const auto InTile = [](const FVector& InLocation) { return FVector2D(FMath::Fmod(InLocation.X, 100.0), FMath::Fmod(InLocation.Y, 100.0)); };
			TestFalse(TEXT("Another tile, another spot"), InTile(A[0].Transform.GetLocation()).Equals(InTile(Other[0].Transform.GetLocation()), 0.01));
		});

		It("stays inside the tile, within the scale range, upright, with a valid mesh", [this]()
		{
			const FTileGridLayout Layout = MakeLayout(64, 64);
			FDecorationLayer Layer = MakeLayer(TEXT("Flowers"), 4.f);
			Layer.ScaleRange = FVector2D(0.5, 0.7);
			Layer.Meshes.Add(TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Engine/BasicShapes/Sphere.Sphere"))));

			TArray<WorldFillRules::FDecorationInstance> Instances;
			for (int32 X = 0; X < 20; ++X) WorldFillRules::Scatter({ Layer }, Layout, MakeSample(FIntPoint(X, 3)), Instances);

			TSet<int32> Meshes;
			for (const WorldFillRules::FDecorationInstance& Instance : Instances)
			{
				const FVector Location = Instance.Transform.GetLocation();
				const FIntPoint Tile = Layout.WorldToTile(Location);
				TestEq(*this, TEXT("Row of its tile"), Tile.Y, 3);
				TestTrue(TEXT("Away from the tile's edges"), FMath::Fmod(Location.X, 100.0) >= 9.99 && FMath::Fmod(Location.X, 100.0) <= 90.01);
				TestTrue(TEXT("Scale in range"), Instance.Transform.GetScale3D().X >= 0.5 && Instance.Transform.GetScale3D().X <= 0.7);
				TestTrue(TEXT("Upright"), FVector::DotProduct(Instance.Transform.GetRotation().GetUpVector(), FVector::UpVector) > 0.999);
				TestTrue(TEXT("Mesh index valid"), Layer.Meshes.IsValidIndex(Instance.Mesh));
				Meshes.Add(Instance.Mesh);
			}
			TestEq(*this, TEXT("Both meshes used"), Meshes.Num(), 2);
		});

		It("matches a fractional density on average and leaves biomes without one empty", [this]()
		{
			const FTileGridLayout Layout = MakeLayout(64, 64);
			const TArray<FDecorationLayer> Layers = { MakeLayer(TEXT("Sparse"), 0.5f) };

			TArray<WorldFillRules::FDecorationInstance> Instances;
			for (int32 Y = 0; Y < 50; ++Y)
			{
				for (int32 X = 0; X < 40; ++X) WorldFillRules::Scatter(Layers, Layout, MakeSample(FIntPoint(X, Y)), Instances);
			}
			const double Average = static_cast<double>(Instances.Num()) / 2000.0;
			TestTrue(FString::Printf(TEXT("Average %.3f near 0.5"), Average), Average > 0.45 && Average < 0.55);

			WorldFillRules::FTileSample Desert = MakeSample(FIntPoint(1, 1));
			Desert.Data.Biome = EBiomeType::Desert;
			Instances.Reset();
			WorldFillRules::Scatter(Layers, Layout, Desert, Instances);
			TestEq(*this, TEXT("No density in the desert"), Instances.Num(), 0);
		});

		It("thins out into patches with clumping, keeping about the same total", [this]()
		{
			const FTileGridLayout Layout = MakeLayout(128, 128);
			FDecorationLayer Layer = MakeLayer(TEXT("Clumped"), 1.f);
			Layer.Clumping = 1.f;
			Layer.ClumpScale = 0.1f;

			int32 Empty = 0;
			int32 Total = 0;
			for (int32 Y = 0; Y < 100; ++Y)
			{
				for (int32 X = 0; X < 100; ++X)
				{
					TArray<WorldFillRules::FDecorationInstance> Instances;
					WorldFillRules::Scatter({ Layer }, Layout, MakeSample(FIntPoint(X, Y)), Instances);
					Empty += Instances.IsEmpty() ? 1 : 0;
					Total += Instances.Num();
				}
			}
			TestTrue(FString::Printf(TEXT("Gaps: %d of 10000 tiles empty"), Empty), Empty > 2000);
			TestTrue(FString::Printf(TEXT("Total %d near 10000"), Total), Total > 7000 && Total < 13000);
		});

		It("skips layers without meshes and puts two layers in different spots", [this]()
		{
			const FTileGridLayout Layout = MakeLayout(8, 8);
			FDecorationLayer NoMesh = MakeLayer(TEXT("Empty"), 2.f);
			NoMesh.Meshes.Reset();
			const TArray<FDecorationLayer> Layers = { NoMesh, MakeLayer(TEXT("Grass"), 1.f), MakeLayer(TEXT("Flowers"), 1.f) };

			TArray<WorldFillRules::FDecorationInstance> Instances;
			WorldFillRules::Scatter(Layers, Layout, MakeSample(FIntPoint(2, 2)), Instances);
			TestEq(*this, TEXT("One each from the two layers with meshes"), Instances.Num(), 2);
			if (Instances.Num() != 2) return;
			TestEq(*this, TEXT("First is grass"), Instances[0].Layer, 1);
			TestEq(*this, TEXT("Second is flowers"), Instances[1].Layer, 2);
			TestFalse(TEXT("Different spots"), Instances[0].Transform.GetLocation().Equals(Instances[1].Transform.GetLocation(), 0.01));
		});
	});

	Describe("UWorldFillSubsystem::DecorationKey", [this]()
	{
		It("changes with what decoration depends on, not with watering", [this]()
		{
			FTileData Tile;
			Tile.Type = ETileType::Grass;
			Tile.Biome = EBiomeType::Plains;
			Tile.Fertility = 40;
			const uint32 Key = UWorldFillSubsystem::DecorationKey(Tile);

			FTileData Watered = Tile;
			Watered.Flags = static_cast<uint8>(ETileFlags::Watered);
			TestEq(*this, TEXT("Watering"), UWorldFillSubsystem::DecorationKey(Watered), Key);

			FTileData Tilled = Tile;
			Tilled.Type = ETileType::Farmland;
			TestNotEqual(TEXT("Tilling"), UWorldFillSubsystem::DecorationKey(Tilled), Key);

			FTileData Occupied = Tile;
			Occupied.Flags = static_cast<uint8>(ETileFlags::Occupied);
			TestNotEqual(TEXT("A tree on it"), UWorldFillSubsystem::DecorationKey(Occupied), Key);

			FTileData Raised = Tile;
			Raised.Height = 1;
			TestNotEqual(TEXT("Height"), UWorldFillSubsystem::DecorationKey(Raised), Key);
		});
	});

	Describe("AWorldFillActor graphs", [this]()
	{
		It("draws resources on 32 m cells, blocking and passable apart, mesh and tint from attributes", [this]()
		{
			UPCGGraph* Graph = AWorldFillActor::BuildResourcesGraph(*GetTransientPackage(), 5000.f, 4000.f);
			TestTrue(TEXT("Hierarchical generation"), Graph->IsHierarchicalGenerationEnabled());
			TestEq(*this, TEXT("Cell size"), Graph->GetDefaultGridSize(), static_cast<uint32>(AWorldFillActor::CellSize));
			TestEq(*this, TEXT("One Resource Points"), CountNodes(*Graph, UPCGResourcePointsSettings::StaticClass()), 1);
			TestEq(*this, TEXT("Two spawners"), CountNodes(*Graph, UPCGStaticMeshSpawnerSettings::StaticClass()), 2);

			for (const UPCGNode* Node : Graph->GetNodes())
			{
				const auto* Spawner = Node ? Cast<UPCGStaticMeshSpawnerSettings>(Node->GetSettings()) : nullptr;
				if (!Spawner) continue;
				const auto* Selector = Cast<UPCGMeshSelectorByAttribute>(Spawner->MeshSelectorParameters);
				if (!TestNotNull(TEXT("Selects by attribute"), Selector)) continue;
				TestEq(*this, TEXT("Mesh attribute"), Selector->AttributeName, FName(TEXT("Mesh")));
				TestTrue(TEXT("Tint from Material"), Selector->bUseAttributeMaterialOverrides && Selector->MaterialOverrideAttributes.Contains(FName(TEXT("Material"))));
				TestEq(*this, TEXT("Cull distance"), Selector->TemplateDescriptor.InstanceEndCullDistance, 5000);
				TestEq(*this, TEXT("Sway distance"), Selector->TemplateDescriptor.WorldPositionOffsetDisableDistance, 4000);
				TestTrue(TEXT("Wind packed as custom data 0"), PacksWind(*Spawner));
				TestTrue(TEXT("Has an input edge"), Node->IsInputPinConnected(PCGPinConstants::DefaultInputLabel));
			}
		});

		It("scatters decoration from tile points through one spawner", [this]()
		{
			UPCGGraph* Graph = AWorldFillActor::BuildDecorationGraph(*GetTransientPackage(), 3000.f, 2000.f);
			TestEq(*this, TEXT("Cell size"), Graph->GetDefaultGridSize(), static_cast<uint32>(AWorldFillActor::CellSize));
			TestEq(*this, TEXT("Tile Points"), CountNodes(*Graph, UPCGTilePointsSettings::StaticClass()), 1);
			TestEq(*this, TEXT("Decoration Points"), CountNodes(*Graph, UPCGDecorationPointsSettings::StaticClass()), 1);
			TestEq(*this, TEXT("One spawner"), CountNodes(*Graph, UPCGStaticMeshSpawnerSettings::StaticClass()), 1);
			for (const UPCGNode* Node : Graph->GetNodes())
			{
				if (Node && Node->GetSettings() && Node->GetSettings()->IsA<UPCGDecorationPointsSettings>())
				{
					TestTrue(TEXT("Decoration fed by tile points"), Node->IsInputPinConnected(PCGPinConstants::DefaultInputLabel));
				}
				if (const auto* Spawner = Node ? Cast<UPCGStaticMeshSpawnerSettings>(Node->GetSettings()) : nullptr)
				{
					TestTrue(TEXT("Wind packed as custom data 0"), PacksWind(*Spawner));
					const auto* Selector = Cast<UPCGMeshSelectorByAttribute>(Spawner->MeshSelectorParameters);
					if (TestNotNull(TEXT("Selects by attribute"), Selector))
					{
						TestEq(*this, TEXT("Sway distance"), Selector->TemplateDescriptor.WorldPositionOffsetDisableDistance, 2000);
					}
				}
			}
		});
	});
}

#endif
