// The two built-in regions on the game grid and the original 1024 map. Run ChillFarmGame.World.Regions
// for the numbers and one hillshaded map per seed and size in Saved/Reports.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "ChillFarmGameCharacter.h"
#include "CropSubsystem.h"
#include "FarmSaveGame.h"
#include "FarmSaveSubsystem.h"
#include "FarTerrain.h"
#include "Generation/TileGenerationContext.h"
#include "Generation/TileGenerationPass.h"
#include "RegionRules.h"
#include "ResourceType.h"
#include "TileReachability.h"
#include "TileTerrain.h"
#include "TileCliffs.h"
#include "TileChunkVisualData.h"
#include "TileVisualGrid.h"
#include "TileWorldGenerator.h"
#include "TileWorldSubsystem.h"

#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Misc/Paths.h"
#include "NavigationInvokerComponent.h"
#include "ProceduralMeshComponent.h"
#include "UObject/Package.h"


namespace RegionSpecPrivate
{
	// Use the same GenerationTest resource set on both maps, without changing any class default.
	bool Generate(FTileGenerationContext& Context, TArray<const UTileGenerationPass*> Passes,
		const TileTestUtils::FTestWorldData& Data, UResourceSet* Resources, double& Seconds)
	{
		Context.Biomes = Data.Biomes;
		Context.DefaultRuleSet = Data.DefaultRules;
		Context.FarmSiteSettings = GetDefault<ATileWorldGenerator>()->GetFarmSiteSettings();
		for (auto*& Pass : Passes)
		{
			const auto* ResourcePass = Cast<UResourcePass>(Pass);
			if (!ResourcePass || !Resources) continue;
			auto* Copy = DuplicateObject<UResourcePass>(ResourcePass, GetTransientPackage());
			Copy->ResourceSet = Resources;
			Pass = Copy;
		}

		const auto Start = FPlatformTime::Seconds();
		const auto bRan = TileGeneration::RunPasses(Passes, Context);
		Seconds = FPlatformTime::Seconds() - Start;
		return bRan && Context.WaterBody.Num() == Context.GetLayout().NumTiles();
	}

	bool IsRiver(const FTileGenerationContext& Context, int32 Index)
	{
		return Context.Grid.GetTiles()[Index].IsWater() && Context.WaterBody[Index] == INDEX_NONE;
	}

	// Test the finished footprint, including widened channels and both diagonals.
	int32 LongestStraight(const FTileGenerationContext& Context)
	{
		const auto& Layout = Context.GetLayout();
		const FIntPoint Directions[] = { { 1, 0 }, { 0, 1 }, { 1, 1 }, { 1, -1 } };
		int32 Longest = 0;
		for (int32 Index = 0; Index < Layout.NumTiles(); ++Index)
		{
			if (!IsRiver(Context, Index)) continue;
			const auto Tile = Layout.ToTile(Index);
			for (const auto& Direction : Directions)
			{
				const auto Back = Tile - Direction;
				if (Layout.Contains(Back) && IsRiver(Context, Layout.ToIndex(Back))) continue;
				int32 Run = 1;
				auto Next = Tile + Direction;
				while (Layout.Contains(Next) && IsRiver(Context, Layout.ToIndex(Next)))
				{
					++Run;
					Next += Direction;
				}
				Longest = FMath::Max(Longest, Run);
			}
		}
		return Longest;
	}

	struct FDrainage
	{
		int32 Sources = 0;
		int32 Junctions = 0;
		int32 Outlets = 0;
		int32 WidestSource = 0;
		int32 NarrowestOutlet = MAX_int32;
	};

	// Sweep the finished grid from the mountain edge to the meadow edge. A junction
	// needs two separated upstream intervals touching the same downstream interval.
	// Counting individual incoming tiles would also count ordinary bends and wide banks.
	FDrainage MeasureDrainage(const FTileGenerationContext& Context)
	{
		const auto& Layout = Context.GetLayout();
		const auto& Weights = Context.Regions.MountainWeight;
		const auto bAcrossX = Weights[0] != Weights[Layout.Size.X - 1];
		const int32 Length = bAcrossX ? Layout.Size.X : Layout.Size.Y;
		const int32 Width = bAcrossX ? Layout.Size.Y : Layout.Size.X;
		const auto River = [&](int32 X, int32 Y)
		{
			if (X < 0) return false;
			const int32 D = Weights[0] > 0.5f ? X : Length - 1 - X;
			return IsRiver(Context, bAcrossX ? Y * Length + D : D * Width + Y);
		};

		FDrainage Result;
		for (int32 X = 0; X < Length; ++X)
		{
			for (int32 Y = 0; Y < Width; ++Y)
			{
				if (!River(X, Y)) continue;
				const int32 Start = Y;
				int32 Incoming = 0;
				while (Y < Width && River(X, Y))
				{
					if (River(X - 1, Y) && (Y == Start || !River(X - 1, Y - 1))) ++Incoming;
					++Y;
				}
				if (Incoming > 1) ++Result.Junctions;
				if (X == Length - 1) ++Result.Outlets;
				if (Incoming == 0)
				{
					++Result.Sources;
					Result.WidestSource = FMath::Max(Result.WidestSource, Y - Start);
				}
				if (X >= Length - 32) Result.NarrowestOutlet = FMath::Min(Result.NarrowestOutlet, Y - Start);
			}
		}
		return Result;
	}

	bool CheckWaterLevels(const FTileGenerationContext& Context)
	{
		const auto Tiles = Context.Grid.GetTiles();
		for (const auto& Edge : Context.WaterNeverAbove)
		{
			if (Tiles[Edge.Value].Height > Tiles[Edge.Key].Height) return false;
		}
		for (const auto& Water : Context.Regions.Water)
		{
			const auto Tile = Context.GetLayout().ToTile(Water.Index);
			for (const auto& Offset : FTileGrid::GetCardinalOffsets())
			{
				const auto* Land = Context.Grid.FindTile(Tile + Offset);
				if (Land && !Land->IsWater() && Land->Height < Tiles[Water.Index].Height) return false;
			}
		}
		return true;
	}

	struct FAreas
	{
		int32 SmallTiles = 0;
		int32 Largest = 0;
		int32 Longest = 0;
	};

	// Four-connected components. Length is the longer map-axis span, a lower bound on
	// the length of a connected path, so a compact patch cannot pass by tile count.
	template <typename Predicate>
	FAreas Measure(const FTileGridLayout& Layout, Predicate Includes)
	{
		FAreas Result;
		TArray<bool> Seen;
		Seen.Init(false, Layout.NumTiles());
		TArray<int32> Queue;
		for (int32 Start = 0; Start < Layout.NumTiles(); ++Start)
		{
			if (Seen[Start] || !Includes(Start, Start)) continue;
			Queue.Reset();
			Queue.Add(Start);
			Seen[Start] = true;
			auto Min = Layout.ToTile(Start);
			auto Max = Min;
			for (int32 Head = 0; Head < Queue.Num(); ++Head)
			{
				const auto Tile = Layout.ToTile(Queue[Head]);
				Min.X = FMath::Min(Min.X, Tile.X);
				Min.Y = FMath::Min(Min.Y, Tile.Y);
				Max.X = FMath::Max(Max.X, Tile.X);
				Max.Y = FMath::Max(Max.Y, Tile.Y);
				for (const auto& Offset : FTileGrid::GetCardinalOffsets())
				{
					if (!Layout.Contains(Tile + Offset)) continue;
					const int32 Next = Layout.ToIndex(Tile + Offset);
					if (Seen[Next] || !Includes(Start, Next)) continue;
					Seen[Next] = true;
					Queue.Add(Next);
				}
			}
			if (Queue.Num() < 30) Result.SmallTiles += Queue.Num();
			Result.Largest = FMath::Max(Result.Largest, Queue.Num());
			Result.Longest = FMath::Max(Result.Longest, 1 + FMath::Max(Max.X - Min.X, Max.Y - Min.Y));
		}
		return Result;
	}

	// Every transect across the divide, including where it bends. Check both the full
	// support of the blend and the distance between the 90% cores.
	bool CheckBorders(const FTileGenerationContext& Context)
	{
		const auto& Layout = Context.GetLayout();
		const auto& Weights = Context.Regions.MountainWeight;
		const auto bAcrossX = Weights[0] != Weights[Layout.Size.X - 1];
		const int32 Lines = bAcrossX ? Layout.Size.Y : Layout.Size.X;
		const int32 Width = bAcrossX ? Layout.Size.X : Layout.Size.Y;
		for (int32 Line = 0; Line < Lines; ++Line)
		{
			int32 Blend = 0;
			int32 Between = 0;
			int32 MountainWidth = 0;
			for (int32 I = 0; I < Width; ++I)
			{
				const int32 Index = bAcrossX ? Line * Width + I : I * Lines + Line;
				const auto Weight = Weights[Index];
				if (Weight >= 0.5f) ++MountainWidth;
				if (Weight > 0.f && Weight < 1.f) ++Blend;
				if (Weight > 0.1f && Weight < 0.9f) ++Between;
			}
			if (Between < 50 || Blend > 150) return false;
			// At 2048 each region extends one more 512 m cell out from the warped divide.
			const int32 Outer = (Width - 1024) / 2;
			const int32 MountainCell = MountainWidth - Outer;
			const int32 MeadowCell = Width - MountainWidth - Outer;
			if (MountainCell < 300 || MountainCell > 600) return false;
			if (MeadowCell < 300 || MeadowCell > 600) return false;
		}
		return true;
	}

	bool CheckFarm(const FTileGenerationContext& Context)
	{
		const int32 Size = Context.FarmSiteSettings.PlotSize;
		const auto* First = Context.Grid.FindTile(Context.ChosenFarmSite);
		if (!First) return false;
		for (int32 Y = 0; Y < Size; ++Y)
		{
			for (int32 X = 0; X < Size; ++X)
			{
				const auto Tile = Context.ChosenFarmSite + FIntPoint(X, Y);
				const auto* Data = Context.Grid.FindTile(Tile);
				if (!Data || !TileFarmSites::IsFlatLand(*Data) || Data->Height != First->Height) return false;
				if (Context.Regions.MeadowWeight(Context.ToIndex(Tile)) < 0.9f) return false;
			}
		}
		return true;
	}

	// Flood down from all summits together. When two islands first touch, this level
	// is the highest saddle to the higher summit. Equal tops share one representative.
	TArray<int32> FindSummits(const FTileGrid& Grid, double Meadow)
	{
		const auto& Layout = Grid.GetLayout();
		const auto Tiles = Grid.GetTiles();
		TArray<TArray<int32>> Levels;
		Levels.SetNum(256);
		const int32 Minimum = FMath::CeilToInt32(Meadow + 40.0);
		for (int32 I = 0; I < Tiles.Num(); ++I)
		{
			if (Tiles[I].Height >= Minimum - 15) Levels[Tiles[I].Height].Add(I);
		}
		TArray<int32> Parent, Peaks;
		Parent.Init(INDEX_NONE, Tiles.Num());
		const auto Root = [&](int32 I)
		{
			while (I != Parent[I])
			{
				Parent[I] = Parent[Parent[I]];
				I = Parent[I];
			}
			return I;
		};
		for (int32 H = 255; H >= Minimum - 15; --H)
		{
			for (const int32 Index : Levels[H])
			{
				Parent[Index] = Index;
				const auto Tile = Layout.ToTile(Index);
				for (int32 Y = -1; Y <= 1; ++Y)
				{
					for (int32 X = -1; X <= 1; ++X)
					{
						const auto Other = Tile + FIntPoint(X, Y);
						if (!Layout.Contains(Other)) continue;
						const int32 Next = Layout.ToIndex(Other);
						if (Parent[Next] == INDEX_NONE) continue;
						int32 A = Root(Index), B = Root(Next);
						if (A == B) continue;
						if (Tiles[A].Height > Tiles[B].Height) Swap(A, B);
						if (Tiles[A].Height >= Minimum && Tiles[A].Height - H >= 15) Peaks.Add(A);
						Parent[A] = B;
					}
				}
			}
		}
		for (int32 I = 0; I < Tiles.Num(); ++I) if (Parent[I] == I && Tiles[I].Height >= Minimum) Peaks.Add(I);
		return Peaks;
	}

	bool WriteMap(const FTileGenerationContext& Context)
	{
		const auto& Layout = Context.GetLayout();
		const auto Tiles = Context.Grid.GetTiles();
		const auto Level = [&](int32 X, int32 Y)
		{
			const int32 Index = FMath::Clamp(X, 0, Layout.Size.X - 1)
				+ Layout.Size.X * FMath::Clamp(Y, 0, Layout.Size.Y - 1);
			return Tiles[Index].Height + (Tiles[Index].IsSlope() ? 0.5f : 0.f);
		};

		TArray<FColor> Pixels;
		Pixels.SetNumUninitialized(Layout.NumTiles());
		for (int32 Index = 0; Index < Layout.NumTiles(); ++Index)
		{
			const auto& Tile = Tiles[Index];
			if (Tile.IsWater())
			{
				Pixels[Index] = IsRiver(Context, Index) ? FColor(33, 150, 216) : FColor(26, 118, 183);
				continue;
			}

			// Light from the north-west. Combine local relief at a ledge with the gradient
			// across several terraces so both the cliff faces and the range stand out.
			const auto Point = Layout.ToTile(Index);
			const auto Gradient = [&](int32 D)
			{
				return Level(Point.X + D, Point.Y) - Level(Point.X - D, Point.Y)
					+ Level(Point.X, Point.Y + D) - Level(Point.X, Point.Y - D);
			};
			const auto Shade = FMath::Clamp(1.f + 0.08f * Gradient(2) + 0.025f * Gradient(10), 0.35f, 1.65f);
			const auto H = Level(Point.X, Point.Y);
			const auto Meadow = FLinearColor(0.31f, 0.47f, 0.095f) * (0.62f + 0.21f * FMath::Min(H, 3.f));
			const auto Pine = FMath::Lerp(FLinearColor(0.025f, 0.12f, 0.085f),
				FLinearColor(0.68f, 0.72f, 0.64f), FMath::SmoothStep(10.f, 72.f, H));
			auto Color = FMath::Lerp(Meadow, Pine, Context.Regions.MountainWeight[Index]) * Shade;
			Color.A = 1.f;
			Pixels[Index] = Color.ToFColor(true);
		}

		const auto Directory = FPaths::ProjectSavedDir() / TEXT("Reports");
		IFileManager::Get().MakeDirectory(*Directory, true);
		const auto Path = Directory / FString::Printf(TEXT("Regions_%d_Seed%d.png"), Layout.Size.X, Context.Seed);
		return FImageUtils::SaveImageByExtension(*Path, FImageView(Pixels.GetData(), Layout.Size.X, Layout.Size.Y));
	}
}

BEGIN_DEFINE_SPEC(FRegionSpec, "ChillFarmGame.World.Regions", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FRegionSpec)

void FRegionSpec::Define()
{
	using namespace RegionSpecPrivate;

	It("stitches a streamed chunk to the distant ground on every side", [this]()
	{
		const auto Layout = TileTestUtils::MakeLayout(23, 21, FVector(500, -1200, 300));
		auto Grid = FTileGrid(Layout);
		for (int32 I = 0; I < Layout.NumTiles(); ++I)
		{
			const auto Tile = Layout.ToTile(I);
			Grid.ApplyMutation(Tile, FTileMutation().SetType(ETileType::Rock).SetHeight(22 + Tile.X + Tile.Y));
		}
		FTileTerrainShape Shape;
		FTileTerrainPalette Palette;
		Palette.bRegions = true;
		FTileTerrainMesh Ground, Water;
		TileTerrain::BuildChunk(Grid, Shape, Palette, { 8, 8 }, { 16, 16 }, Ground, Water);
		auto* Component = NewObject<UProceduralMeshComponent>();
		Component->CreateMeshSection_LinearColor(0, Ground.Positions, Ground.Triangles, Ground.Normals,
			Ground.UV0, Ground.UV1, {}, {}, Ground.Colors, {}, false, false);
		TMap<FIntPoint, FTileChunkVisualData> Near;
		Near.FindOrAdd(FIntPoint(1, 1)).Terrain = Component;
		FProcMeshSection Far, River;
		FarTerrain::BuildPatch(Grid, Shape, Palette, Near, 8, FIntPoint::ZeroValue, Far, River);

		// Count only referenced vertices. Check the projected area as well as positions
		// so a second sheet under the streamed chunk cannot pass the seam check.
		TSet<FVector> Drawn;
		auto Area = 0.0;
		const auto& Indices = Far.ProcIndexBuffer;
		for (int32 I = 0; I < Indices.Num(); I += 3)
		{
			const auto& A = Far.ProcVertexBuffer[Indices[I]].Position;
			const auto& B = Far.ProcVertexBuffer[Indices[I + 1]].Position;
			const auto& C = Far.ProcVertexBuffer[Indices[I + 2]].Position;
			Area += ((C - A) ^ (B - A)).Z * 0.5;
			Drawn.Add(A);
			Drawn.Add(B);
			Drawn.Add(C);
		}
		TestEqual(TEXT("Only the missing area"), Area, (Layout.NumTiles() - 64) * FMath::Square(100.0));
		int32 Missing = 0;
		for (int32 I = 0; I < Ground.Positions.Num(); ++I)
		{
			const auto& UV = Ground.UV0[I];
			if (UV.X != 8 && UV.X != 16 && UV.Y != 8 && UV.Y != 16) continue;
			if (!Drawn.Contains(Ground.Positions[I])) ++Missing;
		}
		TestEqual(TEXT("Unmatched border samples"), Missing, 0);
	});

	It("continues a shore across the seam even when all wet tiles are streamed", [this]()
	{
		const auto Layout = TileTestUtils::MakeLayout(16, 8);
		auto Grid = FTileGrid(Layout);
		for (int32 I = 0; I < Layout.NumTiles(); ++I)
		{
			const auto Tile = Layout.ToTile(I);
			const auto Type = Tile.X == 7 && Tile.Y >= 2 && Tile.Y <= 5 ? ETileType::Water : ETileType::Grass;
			Grid.ApplyMutation(Tile, FTileMutation().SetType(Type).SetHeight(1));
		}
		FTileTerrainShape Shape;
		FTileTerrainPalette Palette;
		Palette.bRegions = true;
		FTileTerrainMesh Ground, Water;
		TileTerrain::BuildChunk(Grid, Shape, Palette, { 0, 0 }, { 8, 8 }, Ground, Water);
		auto* Component = NewObject<UProceduralMeshComponent>();
		Component->CreateMeshSection_LinearColor(0, Ground.Positions, Ground.Triangles, Ground.Normals,
			Ground.UV0, Ground.UV1, {}, {}, Ground.Colors, {}, false, false);
		TMap<FIntPoint, FTileChunkVisualData> Near;
		Near.FindOrAdd(FIntPoint::ZeroValue).Terrain = Component;
		FProcMeshSection Far, River;
		FarTerrain::BuildPatch(Grid, Shape, Palette, Near, 8, FIntPoint::ZeroValue, Far, River);
		TSet<FVector> Sheet;
		for (const uint32 I : River.ProcIndexBuffer) Sheet.Add(River.ProcVertexBuffer[I].Position);
		int32 Shared = 0;
		for (int32 I = 0; I < Water.Positions.Num(); ++I)
		{
			if (Water.UV0[I].X != 8.0) continue;
			++Shared;
			TestTrue(TEXT("Matching water surface"), Sheet.Contains(Water.Positions[I]));
		}
		TestTrue(TEXT("Shore reaches the seam"), Shared > 0);
	});

	It("builds navigation around the farmer inside the streamed ground", [this]()
	{
		const auto* Farmer = GetDefault<AChillFarmGameCharacter>();
		const auto* Invoker = Farmer->FindComponentByClass<UNavigationInvokerComponent>();
		if (!TestNotNull(TEXT("Navigation invoker"), Invoker)) return;
		TestTrue(TEXT("Active on spawn"), Invoker->bAutoActivate);
		TestTrue(TEXT("Local generation with a removal margin"), Invoker->GetGenerationRadius() > 0.f
			&& Invoker->GetGenerationRadius() < Invoker->GetRemovalRadius()
			&& Invoker->GetRemovalRadius() < GetDefault<ATileVisualGrid>()->StreamRadius);
	});

	It("refuses a different map size before applying any saved changes", [this]()
	{
		auto* Tiles = NewObject<UTileWorldSubsystem>();
		Tiles->SetGrid(TileTestUtils::MakeGrid({ TEXT("G") }));
		auto* Crops = NewObject<UCropSubsystem>();
		Crops->BindToTileWorld(*Tiles);
		auto* Saves = NewObject<UFarmSaveSubsystem>();
		Saves->Bind(*Tiles, *Crops, nullptr);
		auto* Old = NewObject<UFarmSaveGame>();
		Saves->Capture(*Old);
		// Keep the hash identical so size alone must reject the save.
		Old->MapSize = FIntPoint(1024, 1024);
		auto& Edit = Old->Tiles.AddDefaulted_GetRef();
		Edit.Coordinates = FIntPoint::ZeroValue;
		Edit.Tile.Type = ETileType::Water;
		FString Error;
		TestFalse(TEXT("Refused"), Saves->Apply(*Old, &Error));
		TestTrue(TEXT("Reports the old dimensions"), Error.Contains(TEXT("1024 x 1024")));
		TestTrue(TEXT("No edit applied"), Tiles->GetGrid().GetTiles()[0].Type == ETileType::Grass);
	});

	const auto CheckMap = [this](int32 Seed, int32 Size)
	{
		const auto Name = FString::Printf(TEXT("generates a meadow valley and mountain range for seed %d at %d"),
			Seed, Size);
		It(Name, [this, Seed, Size]()
		{
			TileTestUtils::FTestWorldData Data;
			Data.Biomes = LoadObject<UBiomeTypeDataSet>(nullptr,
				TEXT("/Game/ChillFarmGame/GenerationTest/DA_BiomesSet.DA_BiomesSet"));
			Data.DefaultRules = LoadObject<UTilesGenerationRuleSet>(nullptr,
				TEXT("/Game/ChillFarmGame/GenerationTest/TileGenerationRules/")
				TEXT("DA_Tiles_GenerationRules_Default.DA_Tiles_GenerationRules_Default"));
			if (!TestTrue(TEXT("GenerationTest data"), Data.Biomes && Data.DefaultRules)) return;
			auto* Resources = LoadObject<UResourceSet>(nullptr,
				TEXT("/Game/ChillFarmGame/GenerationTest/DA_ResourceSet.DA_ResourceSet"),
				nullptr, LOAD_NoWarn | LOAD_Quiet);

			const auto* Generator = GetDefault<ATileWorldGenerator>();
			auto Layout = Generator->MakeLayout();
			const auto bGameSize = Layout.Size == FIntPoint(2048, 2048)
				&& Layout.TileSize == 100.f && Layout.LevelHeight == 100.f;
			if (!TestTrue(TEXT("2048 metres square"), bGameSize)) return;
			Layout.Size = FIntPoint(Size, Size);
			const int32 Total = Layout.NumTiles();
			double OffTime, OnTime;
			int32 OffRivers = 0;
			{
				// Compare the off switch against the generator's unaugmented pass list, tile for tile.
				TArray<const UTileGenerationPass*> Original;
				for (const UTileGenerationPass* Pass : Generator->GetPasses()) Original.Add(Pass);
				FTileGrid Baseline(Layout);
				{
					// Release the per-tile fields before running the second pipeline.
					FTileGenerationContext Before(Baseline, Seed);
					double BaselineTime;
					const auto bBaseline = Generate(Before, Original, Data, Resources, BaselineTime);
					if (!TestTrue(TEXT("Original pipeline"), bBaseline)) return;
				}

				FTileGrid Disabled(Layout);
				FTileGenerationContext Off(Disabled, Seed);
				const auto bDisabled = Generate(Off, Generator->MakePassList(false), Data, Resources, OffTime);
				if (!TestTrue(TEXT("Regions off"), bDisabled)) return;
				TestFalse(TEXT("No layout when off"), Off.Regions.IsEnabled());
				int32 Differences = 0;
				for (int32 I = 0; I < Total; ++I)
				{
					if (Baseline.GetTiles()[I] != Disabled.GetTiles()[I]) ++Differences;
					if (IsRiver(Off, I)) ++OffRivers;
				}
				TestEqual(TEXT("Changed tiles when off"), Differences, 0);
				TestTrue(TEXT("Reference rivers present"), OffRivers > 0);
			}

			FTileGrid Grid(Layout);
			FTileGenerationContext Context(Grid, Seed);
			const auto bEnabled = Generate(Context, Generator->MakePassList(true), Data, Resources, OnTime);
			if (!TestTrue(TEXT("Regions on"), bEnabled)) return;
			AddInfo(FString::Printf(TEXT("%d seed %d generation off %.3f s, on %.3f s (%.2fx)"),
				Size, Seed, OffTime, OnTime, OnTime / FMath::Max(OffTime, 0.000001)));
			const auto& Map = Context.Regions;
			if (!TestEqual(TEXT("One weight per tile"), Map.MountainWeight.Num(), Total)) return;
			TestTrue(TEXT("Saved hillshaded map"), WriteMap(Context));
			TestTrue(TEXT("300 to 600 m cells, 50 to 150 m blend"), CheckBorders(Context));
			const auto Repeat = RegionRules::Generate(Layout, Context.MakeStream(RegionRules::LayoutSalt),
				RegionRules::Meadow(), RegionRules::Mountains());
			TestTrue(TEXT("Same layout for the seed"), Repeat.MountainWeight == Map.MountainWeight
				&& Repeat.Levels == Map.Levels && Repeat.Water == Map.Water && Repeat.Flow == Map.Flow);

			const auto Tiles = Grid.GetTiles();
			const auto Mountain = [&](int32 I) { return Map.MountainWeight[I] >= 0.9f; };
			const auto Meadow = [&](int32 I) { return Map.MeadowWeight(I) >= 0.9f; };
			int32 MountainTiles = 0, MeadowTiles = 0, MeadowRivers = 0;
			int32 MountainSum = 0, MeadowSum = 0, Peak = 0;
			int32 Histogram[256] = {};
			int32 Snow = 0, LowSnow = 0;
			auto bWeights = true;
			auto bLevels = true;
			for (int32 I = 0; I < Total; ++I)
			{
				const auto W = Map.MountainWeight[I];
				bWeights &= W >= 0.f && W <= 1.f && FMath::IsNearlyEqual(W + Map.MeadowWeight(I), 1.f);
				const int32 Height = Tiles[I].Height;
				bLevels &= Tiles[I].IsGenerated() && TileData::GetTopLevel(Tiles[I]) <= Map.Mountains.MaxLevel;
				const auto Point = Layout.ToTile(I);
				if (TileTerrain::SnowCover(FVector2D(Point.X, Point.Y), Height, 1.0) > 0.f)
				{
					++Snow;
					if (Height <= RegionRules::SnowLine) ++LowSnow;
				}
				if (Mountain(I))
				{
					++MountainTiles;
					++Histogram[Height];
					MountainSum += Height;
					Peak = FMath::Max(Peak, Height);
				}
				if (!Meadow(I)) continue;
				++MeadowTiles;
				MeadowSum += Height;
				if (IsRiver(Context, I)) ++MeadowRivers;
			}
			TestTrue(TEXT("Weights in range and sum to one"), bWeights);
			TestTrue(TEXT("Generated terrain within regional cap"), bLevels);
			if (!TestTrue(TEXT("Both cores present"), MountainTiles > 0 && MeadowTiles > 0)) return;
			const auto Mean = static_cast<double>(MeadowSum) / MeadowTiles;
			const auto Summits = FindSummits(Grid, Mean);
			TArray<FTileCliffFace> Faces;
			TileCliffs::CollectFaces(Grid, FIntPoint::ZeroValue, Layout.Size, Faces);
			int32 MaxWall = 0;
			for (const auto& Face : Faces)
			{
				MaxWall = FMath::Max(MaxWall, Face.TopLevel - Face.BottomLevel);
			}
			AddInfo(FString::Printf(TEXT("Piece mode: %d stretched walls, tallest %d levels"), Faces.Num(), MaxWall));
			FString Tops;
			for (const int32 I : Summits)
			{
				const auto Tile = Layout.ToTile(I);
				Tops += FString::Printf(TEXT(" (%d,%d)=%d"), Tile.X, Tile.Y, Tiles[I].Height);
			}
			AddInfo(FString::Printf(TEXT("Seed %d meadow %.2f, prominent summits %d:%s"),
				Seed, Mean, Summits.Num(), *Tops));
			TestTrue(TEXT("Three summits at +40 with 15 levels of prominence"), Summits.Num() >= 3);
			TestTrue(TEXT("Highest summit 60 to 100 above meadow"), Peak - Mean >= 60.0 && Peak - Mean <= 100.0);
			TestTrue(TEXT("Snow only above snow line"), Snow > 0 && !LowSnow);
			int32 Pines = 0, HighTrees = 0, MeadowTrees = 0;
			for (const auto& Resource : Context.Resources)
			{
				const auto Id = Resource.Type->GetResourceId();
				if (Id != TEXT("Oak") && Id != TEXT("Pine")) continue;
				const int32 I = Layout.ToIndex(Resource.Tile);
				if (Meadow(I)) ++MeadowTrees;
				if (TileData::GetTopLevel(Tiles[I]) > RegionRules::TreeLine) ++HighTrees;
				if (Id == TEXT("Pine") && Tiles[I].Height >= 10) ++Pines;
			}
			TestTrue(TEXT("Pines on the slopes, meadow open, no high trees"), Pines > 0 && !HighTrees && !MeadowTrees);
			AddInfo(FString::Printf(TEXT("Pines from level 10: %d, high trees %d, meadow trees %d, snow %d, low %d"),
				Pines, HighTrees, MeadowTrees, Snow, LowSnow));

			const auto Percentile = [&](int32 Percent)
			{
				int32 Accumulated = 0;
				for (int32 H = 0; H <= Peak; ++H)
				{
					Accumulated += Histogram[H];
					if (Accumulated * 100 >= MountainTiles * Percent) return H;
				}
				return Peak;
			};
			const int32 Spread = Percentile(90) - Percentile(10);
			const int32 Median = Percentile(50);
			const auto Difference = static_cast<double>(MountainSum) / MountainTiles
				- static_cast<double>(MeadowSum) / MeadowTiles;
			const int32 Top = Histogram[Peak] + (Peak > 0 ? Histogram[Peak - 1] : 0);
			int32 Foothills = 0;
			for (int32 H = 0; H <= RegionRules::TreeLine; ++H) Foothills += Histogram[H];
			const auto Patches = Measure(Layout, [&](int32 Start, int32 I)
			{
				return Mountain(I) && Tiles[I].Height <= RegionRules::TreeLine
					&& Tiles[I].Height == Tiles[Start].Height;
			});
			const auto Ridges = Measure(Layout, [&](int32, int32 I)
			{
				return Mountain(I) && (Tiles[I].Height >= Median + 3 || Tiles[I].Height >= Peak - 1);
			});
			const auto Rivers = Measure(Layout, [&](int32, int32 I) { return Meadow(I) && IsRiver(Context, I); });
			const auto Lakes = Measure(Layout, [&](int32, int32 I)
			{
				return Mountain(I) && Tiles[I].IsWater() && Context.WaterBody[I] != INDEX_NONE;
			});
			const auto Network = MeasureDrainage(Context);
			AddInfo(FString::Printf(TEXT("Seed %d sources %d, confluences %d, widest source %d, narrowest outlet %d"),
				Seed, Network.Sources, Network.Junctions, Network.WidestSource, Network.NarrowestOutlet));
			TestTrue(TEXT("Separate rivers join"), Network.Sources >= 2 && Network.Junctions >= 1);
			TestEqual(TEXT("One river mouth per kilometre of range"), Network.Outlets, Size / 1024);
			TestTrue(TEXT("Downstream wider than source"), Network.NarrowestOutlet != MAX_int32
				&& Network.NarrowestOutlet > Network.WidestSource);
			TestTrue(TEXT("No uphill flow or water above land"), CheckWaterLevels(Context));
			const int32 Straight = LongestStraight(Context);
			const auto Density = static_cast<double>(MeadowRivers) / MeadowTiles;
			const auto Reference = static_cast<double>(OffRivers) / Total;
			TArray<int32> Walk;
			const int32 Areas = TileReachability::ComputeWalkRegions(Grid, Walk);

			const auto Small = 100.0 * Patches.SmallTiles / FMath::Max(1, Foothills);
			AddInfo(FString::Printf(TEXT("Seed %d p90-p10 %d, mean gap %.2f, small %.2f%%, top %.2f%%, ridge %d, ")
				TEXT("river %.3f%% (off %.3f%%), span %d, straight %d, lake %d, walk areas %d, farm %s"),
				Seed, Spread, Difference, Small, 100.0 * Top / MountainTiles,
				Ridges.Longest, 100.0 * Density, 100.0 * Reference, Rivers.Longest, Straight, Lakes.Largest, Areas,
				*Context.ChosenFarmSite.ToString()));
			TestTrue(TEXT("Mountain p90 minus p10 at least 5"), Spread >= 5);
			TestTrue(TEXT("Mountain mean at least 3 levels higher"), Difference >= 3.0);
			TestTrue(TEXT("At most 8% of foothills in patches under 30"), Patches.SmallTiles * 100 <= Foothills * 8);
			TestTrue(TEXT("At most 35% in top two levels"), Top * 100 <= MountainTiles * 35);
			TestTrue(TEXT("Ridge spans at least 150 tiles"), Ridges.Longest >= 150);
			TestTrue(TEXT("Meadow river density at least 60% of reference"), Density >= 0.6 * Reference);
			TestTrue(TEXT("Meadow river spans at least 200 tiles"), Rivers.Longest >= 200);
			TestTrue(TEXT("No river straight over 24 tiles"), Straight <= 24);
			TestTrue(TEXT("Mountain lakes at most 400 tiles"), Lakes.Largest <= 400);
			TestEqual(TEXT("All walkable tiles connect"), Areas, 1);
			TestTrue(TEXT("Chosen plot is flat in the meadow core"), CheckFarm(Context));
		});
	};
	for (const int32 Seed : { 1, 2, 5 })
	{
		CheckMap(Seed, 1024);
		CheckMap(Seed, 2048);
	}
}

#endif // WITH_DEV_AUTOMATION_TESTS
