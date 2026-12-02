// Specs for the Resources pass: where resources may stand, spacing and density, farm sites kept clear
// and joined to the roads, and the same resources for the same seed.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "ResourceType.h"
#include "TileFarmSites.h"
#include "TileReachability.h"
#include "Generation/TileGenerationContext.h"
#include "Generation/TileGenerationPasses.h"
#include "ResourceSubsystem.h"
#include "ResourceLook.h"
#include "TileInfo.h"
#include "TileWorldSubsystem.h"

using namespace TileTestUtils;

namespace ResourcesSpecPrivate
{
	// A type that may go almost anywhere: every natural surface, right next to water and roads, no
	// spacing. Tests narrow down the one rule they check.
	UResourceTypeData* MakeType(const TCHAR* InId, float InDensity, int32 InSpacing = 1, EBiomeType InBiome = EBiomeType::Plains)
	{
		auto* Type = NewObject<UResourceTypeData>();
		Type->Id = InId;
		Type->Density.Add(InBiome, InDensity);
		Type->MinSpacing = InSpacing;
		Type->AllowedTiles = { ETileType::Grass, ETileType::Dirt, ETileType::Sand, ETileType::Rock };
		Type->MinWaterDistance = 1;
		Type->MinRoadDistance = 1;
		return Type;
	}

	UResourcePass* MakePass(std::initializer_list<UResourceTypeData*> InTypes, int32 InSiteMargin = 0)
	{
		auto* Set = NewObject<UResourceSet>();
		for (UResourceTypeData* Type : InTypes) Set->Types.Add(Type);
		auto* Pass = NewObject<UResourcePass>();
		Pass->ResourceSet = Set;
		Pass->SiteMargin = InSiteMargin;
		return Pass;
	}

	FTileFarmSite MakeSite(const FIntPoint& InMin, int32 InSize, int32 InScore)
	{
		FTileFarmSite Site;
		Site.Min = InMin;
		Site.Size = InSize;
		Site.Score = InScore;
		return Site;
	}

	TArray<FTileResource> Run(FTileGrid& InOutGrid, const UResourcePass* InPass, TArray<FTileFarmSite> InSites = {}, const FIntPoint& InChosen = FIntPoint::NoneValue, int32 InPlotSize = 6)
	{
		FTileGenerationContext Context(InOutGrid, 7);
		Context.FarmSites = MoveTemp(InSites);
		Context.FarmSiteSettings.PlotSize = InPlotSize;
		Context.ChosenFarmSite = InChosen;
		InPass->Execute(Context);
		return Context.Resources;
	}

	bool HasResourceAt(TConstArrayView<FTileResource> InResources, const FIntPoint& InTile)
	{
		return InResources.ContainsByPredicate([&InTile](const FTileResource& Resource) { return Resource.Tile == InTile; });
	}

	int32 CountOccupied(const FTileGrid& InGrid)
	{
		int32 Count = 0;
		for (const FTileData& Tile : InGrid.GetTiles()) Count += Tile.HasFlag(ETileFlags::Occupied) ? 1 : 0;
		return Count;
	}

	FTileGrid MakeGrass(int32 InSizeX, int32 InSizeY)
	{
		FTileGrid Grid(MakeLayout(InSizeX, InSizeY));
		for (int32 Index = 0; Index < Grid.GetLayout().NumTiles(); ++Index)
		{
			Grid.ApplyMutation(Grid.GetLayout().ToTile(Index), FTileMutation().SetType(ETileType::Grass).SetBiome(EBiomeType::Plains));
		}
		return Grid;
	}

	// Tiles a character can walk to from any road, around the blocking resources (or through them all
	// when InResources is empty).
	TArray<bool> ReachFromRoads(const FTileGrid& InGrid, TConstArrayView<FTileResource> InResources)
	{
		const FTileGridLayout& Layout = InGrid.GetLayout();
		TArray<bool> Blocked;
		Blocked.Init(false, Layout.NumTiles());
		for (const FTileResource& Resource : InResources)
		{
			if (Resource.Type && Resource.Type->bBlocksMovement) Blocked[Layout.ToIndex(Resource.Tile)] = true;
		}

		TArray<bool> Reached;
		Reached.Init(false, Layout.NumTiles());
		TArray<int32> Queue;
		for (int32 Index = 0; Index < Layout.NumTiles(); ++Index)
		{
			if (InGrid.GetTiles()[Index].Type != ETileType::Road) continue;
			Reached[Index] = true;
			Queue.Add(Index);
		}
		for (int32 Head = 0; Head < Queue.Num(); ++Head)
		{
			const FIntPoint Tile = Layout.ToTile(Queue[Head]);
			for (const FIntPoint& Offset : FTileGrid::GetCardinalOffsets())
			{
				const FIntPoint Next = Tile + Offset;
				if (!Layout.Contains(Next)) continue;
				const int32 NextIndex = Layout.ToIndex(Next);
				if (Reached[NextIndex] || Blocked[NextIndex]) continue;
				if (!TileReachability::CanStep(InGrid.GetTile(Tile), InGrid.GetTile(Next), Offset)) continue;
				Reached[NextIndex] = true;
				Queue.Add(NextIndex);
			}
		}
		return Reached;
	}

	// The default pipeline on the test world data with a tree and a rock type.
	struct FGenerated
	{
		FTileGrid Grid;
		TArray<FTileFarmSite> Sites;
		TArray<FTileResource> Resources;
		FTileGrid GridWithoutResources;
	};

	FGenerated Generate(int32 InSeed, const FIntPoint& InSize)
	{
		const FTestWorldData Data = MakeTestWorldData();

		UResourceTypeData* Tree = MakeType(TEXT("Tree"), 0.15f, 2);
		Tree->Density.Add(EBiomeType::Forest, 0.5f);
		Tree->AllowedTiles = { ETileType::Grass, ETileType::Dirt };
		Tree->MinWaterDistance = 2;
		Tree->MinRoadDistance = 2;
		Tree->Clumping = 0.6f;
		UResourceTypeData* Rock = MakeType(TEXT("Rock"), 0.03f, 3);
		Rock->Density.Add(EBiomeType::Forest, 0.02f);

		FGenerated Result;
		for (const bool bWithResources : { false, true })
		{
			FDefaultPasses Passes = MakeDefaultPasses(4);
			if (bWithResources) Passes.Resources = MakePass({ Tree, Rock }, 1);

			FTileGrid Grid(MakeLayout(InSize.X, InSize.Y));
			FTileGenerationContext Context(Grid, InSeed);
			Context.Biomes = Data.Biomes;
			Context.DefaultRuleSet = Data.DefaultRules;
			Context.FarmSiteSettings = MakeTestSiteSettings();
			TileGeneration::RunPasses(Passes.List(), Context);

			if (!bWithResources)
			{
				Result.GridWithoutResources = MoveTemp(Grid);
				continue;
			}
			Result.Grid = MoveTemp(Grid);
			Result.Sites = Context.FarmSites;
			Result.Resources = Context.Resources;
		}
		return Result;
	}

	bool SameResources(TConstArrayView<FTileResource> A, TConstArrayView<FTileResource> B)
	{
		if (A.Num() != B.Num()) return false;
		for (int32 Index = 0; Index < A.Num(); ++Index)
		{
			if (A[Index].Tile != B[Index].Tile || A[Index].Type->GetResourceId() != B[Index].Type->GetResourceId() || A[Index].Variant != B[Index].Variant || A[Index].Seed != B[Index].Seed) return false;
		}
		return true;
	}

	// A grass tile world and a resource subsystem holding one tree per listed tile, handed over the
	// way the generator does it (the tiles already occupied).
	struct FResourceWorld
	{
		UTileWorldSubsystem* Tiles = nullptr;
		UResourceSubsystem* Resources = nullptr;
		UResourceTypeData* Tree = nullptr;
	};

	FTileResource MakeResource(const FIntPoint& InTile, UResourceTypeData* InType, int32 InSeed = 1)
	{
		FTileResource Resource;
		Resource.Tile = InTile;
		Resource.Type = InType;
		Resource.Seed = InSeed;
		return Resource;
	}

	FResourceWorld MakeResourceWorld(std::initializer_list<FIntPoint> InTrees)
	{
		FResourceWorld World;
		World.Tree = MakeType(TEXT("Tree"), 1.f);
		FTileGrid Grid = MakeGrass(8, 8);
		TArray<FTileResource> Generated;
		for (const FIntPoint& Tile : InTrees)
		{
			Grid.ApplyMutation(Tile, FTileMutation().SetFlag(ETileFlags::Occupied, true));
			Generated.Add(MakeResource(Tile, World.Tree));
		}

		World.Tiles = NewObject<UTileWorldSubsystem>();
		World.Tiles->SetGrid(MoveTemp(Grid));
		World.Resources = NewObject<UResourceSubsystem>();
		World.Resources->BindToTileWorld(*World.Tiles);
		World.Resources->SetGeneratedResources(Generated);
		return World;
	}

	FTileChangeContext MakeGameplayContext()
	{
		FTileChangeContext Context;
		Context.Source = ETileMutationSource::Gameplay;
		Context.Step = TEXT("Chop");
		return Context;
	}

	bool HasLine(const FTileDescription& InDescription, const TCHAR* InText)
	{
		return InDescription.Lines.ContainsByPredicate([InText](const FText& Line) { return Line.ToString() == InText; });
	}
}

using namespace ResourcesSpecPrivate;


BEGIN_DEFINE_SPEC(FResourcesSpec, "ChillFarmGame.TileWorld.Resources", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FResourcesSpec)

void FResourcesSpec::Define()
{
	Describe("UResourcePass", [this]()
	{
		It("changes nothing without a resource set", [this]()
		{
			FTileGrid Grid = MakeGrass(8, 8);
			const auto* Pass = NewObject<UResourcePass>();
			TestEq(*this, TEXT("Resources"), Run(Grid, Pass).Num(), 0);
			TestEq(*this, TEXT("Occupied tiles"), CountOccupied(Grid), 0);
		});

		It("never places on water, roads, farmland or slopes", [this]()
		{
			FTileGrid Grid = MakeGrid({
				TEXT("GGGGGG"),
				TEXT("GPPGFG"),
				TEXT("GGGGWW"),
			});
			Grid.ApplyMutation(FIntPoint(0, 0), FTileMutation().SetSlope(Corners(ETileCorner::NorthWest | ETileCorner::NorthEast)));

			const TArray<FTileResource> Resources = Run(Grid, MakePass({ MakeType(TEXT("Tree"), 1.f) }));
			for (const FTileResource& Resource : Resources)
			{
				const FTileData& Tile = Grid.GetTile(Resource.Tile);
				TestEq(*this, FString::Printf(TEXT("Surface under %s"), *ToTestString(Resource.Tile)), Tile.Type, ETileType::Grass);
				TestFalse(FString::Printf(TEXT("%s is a slope"), *ToTestString(Resource.Tile)), Tile.IsSlope());
			}
			// Every other grass tile gets one at density 1.
			TestEq(*this, TEXT("Resources"), Resources.Num(), 12);
		});

		It("marks every resource tile occupied and no other", [this]()
		{
			FTileGrid Grid = MakeGrass(10, 10);
			const TArray<FTileResource> Resources = Run(Grid, MakePass({ MakeType(TEXT("Tree"), 0.4f) }));
			TestTrue(TEXT("Some placed"), Resources.Num() > 0);
			TestEq(*this, TEXT("Occupied tiles"), CountOccupied(Grid), Resources.Num());
			for (const FTileResource& Resource : Resources)
			{
				TestTrue(FString::Printf(TEXT("%s occupied"), *ToTestString(Resource.Tile)), Grid.GetTile(Resource.Tile).HasFlag(ETileFlags::Occupied));
			}
		});

		It("lists resources in grid order", [this]()
		{
			FTileGrid Grid = MakeGrass(12, 12);
			const TArray<FTileResource> Resources = Run(Grid, MakePass({ MakeType(TEXT("Tree"), 0.5f), MakeType(TEXT("Rock"), 0.5f) }));
			for (int32 Index = 1; Index < Resources.Num(); ++Index)
			{
				const FTileGridLayout& Layout = Grid.GetLayout();
				TestTrue(TEXT("Ordered"), Layout.ToIndex(Resources[Index - 1].Tile) < Layout.ToIndex(Resources[Index].Tile));
			}
		});

		It("keeps to the type's surfaces, fertility and moisture", [this]()
		{
			FTileGrid Grid = MakeGrid({
				TEXT("GDSGDSGDSG"),
				TEXT("DSGDSGDSGD"),
				TEXT("SGDSGDSGDS"),
			});
			for (int32 Y = 0; Y < 3; ++Y)
			{
				for (int32 X = 0; X < 10; ++X)
				{
					Grid.ApplyMutation(FIntPoint(X, Y), FTileMutation().SetFertility(X < 5 ? 30 : 80).SetMoisture(Y == 2 ? 90 : 40));
				}
			}

			UResourceTypeData* Type = MakeType(TEXT("Bush"), 1.f);
			Type->AllowedTiles = { ETileType::Dirt };
			Type->MinFertility = 50;
			Type->MaxMoisture = 60;
			const TArray<FTileResource> Resources = Run(Grid, MakePass({ Type }));

			TestTrue(TEXT("Some placed"), Resources.Num() > 0);
			for (const FTileResource& Resource : Resources)
			{
				const FTileData& Tile = Grid.GetTile(Resource.Tile);
				TestEq(*this, TEXT("Surface"), Tile.Type, ETileType::Dirt);
				TestTrue(TEXT("Fertile enough"), Tile.Fertility >= 50);
				TestTrue(TEXT("Dry enough"), Tile.Moisture <= 60);
			}
			// Dirt at X >= 5 in rows 0 and 1: (7, 0), (6, 1), (9, 1).
			TestEq(*this, TEXT("Resources"), Resources.Num(), 3);
		});

		It("keeps to the type's distances from water and roads", [this]()
		{
			const auto MakeStrip = []()
			{
				return MakeGrid({ TEXT("WGGGGGGP"), TEXT("WGGGGGGP"), TEXT("WGGGGGGP") });
			};

			UResourceTypeData* Far = MakeType(TEXT("Far"), 1.f);
			Far->MinWaterDistance = 3;
			Far->MinRoadDistance = 3;
			FTileGrid Grid = MakeStrip();
			for (const FTileResource& Resource : Run(Grid, MakePass({ Far })))
			{
				TestTrue(FString::Printf(TEXT("%s is 3 or more from water and road"), *ToTestString(Resource.Tile)), Resource.Tile.X == 3 || Resource.Tile.X == 4);
			}
			TestEq(*this, TEXT("Far from both"), CountOccupied(Grid), 6);

			UResourceTypeData* Bank = MakeType(TEXT("Bank"), 1.f);
			Bank->MaxWaterDistance = 1;
			FTileGrid BankGrid = MakeStrip();
			for (const FTileResource& Resource : Run(BankGrid, MakePass({ Bank })))
			{
				TestEq(*this, TEXT("Next to water"), Resource.Tile.X, 1);
			}
			TestEq(*this, TEXT("On the bank"), CountOccupied(BankGrid), 3);
		});

		It("keeps two of a type at least MinSpacing apart", [this]()
		{
			FTileGrid Grid = MakeGrass(40, 40);
			const TArray<FTileResource> Resources = Run(Grid, MakePass({ MakeType(TEXT("Tree"), 1.f, 3) }));

			// A dense packing of spacing 3 holds about one per 8 tiles; blue noise fills well over half of that.
			TestTrue(FString::Printf(TEXT("Fills the area (%d)"), Resources.Num()), Resources.Num() > 80);
			bool bAllApart = true;
			for (int32 A = 0; A < Resources.Num(); ++A)
			{
				for (int32 B = A + 1; B < Resources.Num(); ++B)
				{
					const FIntPoint Delta = Resources[A].Tile - Resources[B].Tile;
					bAllApart &= Delta.X * Delta.X + Delta.Y * Delta.Y >= 9;
				}
			}
			TestTrue(TEXT("No two closer than 3 tiles"), bAllApart);
		});

		It("lets different types stand side by side", [this]()
		{
			FTileGrid Grid = MakeGrass(20, 20);
			const TArray<FTileResource> Resources = Run(Grid, MakePass({ MakeType(TEXT("Tree"), 1.f, 4), MakeType(TEXT("Rock"), 1.f, 4) }));
			bool bNeighbors = false;
			for (const FTileResource& Resource : Resources)
			{
				if (Resource.Type->Id != FName(TEXT("Tree"))) continue;
				for (const FIntPoint& Offset : FTileGrid::GetCardinalOffsets())
				{
					bNeighbors |= Resources.ContainsByPredicate([&](const FTileResource& Other)
					{
						return Other.Tile == Resource.Tile + Offset && Other.Type->Id == FName(TEXT("Rock"));
					});
				}
			}
			TestTrue(TEXT("A rock next to a tree"), bNeighbors);
		});

		It("places about the biome's density", [this]()
		{
			FTileGrid Grid = MakeGrass(64, 64);
			const int32 Placed = Run(Grid, MakePass({ MakeType(TEXT("Tree"), 0.3f) })).Num();
			const float Share = static_cast<float>(Placed) / (64 * 64);
			TestTrue(FString::Printf(TEXT("Share %.3f near 0.3"), Share), Share > 0.26f && Share < 0.34f);
		});

		It("places nothing in a biome without a density", [this]()
		{
			FTileGrid Grid = MakeGrass(16, 16);
			TestEq(*this, TEXT("Forest-only type on plains"), Run(Grid, MakePass({ MakeType(TEXT("Pine"), 1.f, 1, EBiomeType::Forest) })).Num(), 0);
		});

		It("gives each resource one of its type's meshes", [this]()
		{
			UResourceTypeData* Type = MakeType(TEXT("Tree"), 1.f);
			Type->Meshes.SetNum(3);
			FTileGrid Grid = MakeGrass(10, 10);
			TSet<uint8> Variants;
			for (const FTileResource& Resource : Run(Grid, MakePass({ Type })))
			{
				TestTrue(TEXT("Variant in range"), Resource.Variant < 3);
				Variants.Add(Resource.Variant);
			}
			TestEq(*this, TEXT("Every variant used"), Variants.Num(), 3);
		});

		It("keeps good farm sites and the chosen site clear, with the margin", [this]()
		{
			FTileGrid Grid = MakeGrass(30, 30);
			const TArray<FTileResource> Resources = Run(Grid, MakePass({ MakeType(TEXT("Tree"), 1.f) }, 1),
				{ MakeSite(FIntPoint(5, 5), 6, 100), MakeSite(FIntPoint(18, 18), 6, 10) }, FIntPoint(18, 5));

			bool bGoodClear = true;
			bool bChosenClear = true;
			for (int32 Y = 4; Y <= 11; ++Y)
			{
				for (int32 X = 4; X <= 11; ++X) bGoodClear &= !HasResourceAt(Resources, FIntPoint(X, Y));
				for (int32 X = 17; X <= 24; ++X) bChosenClear &= !HasResourceAt(Resources, FIntPoint(X, Y));
			}
			TestTrue(TEXT("Good site and its margin clear"), bGoodClear);
			TestTrue(TEXT("Chosen site and its margin clear"), bChosenClear);
			TestTrue(TEXT("A poor site is not kept clear"), HasResourceAt(Resources, FIntPoint(20, 20)));
			TestTrue(TEXT("Next to the margin is free to use"), HasResourceAt(Resources, FIntPoint(12, 8)));

			auto* AllClear = MakePass({ MakeType(TEXT("Tree"), 1.f) });
			AllClear->bKeepAllSitesClear = true;
			FTileGrid Other = MakeGrass(30, 30);
			TestFalse(TEXT("Every site kept clear when asked"), HasResourceAt(Run(Other, AllClear, { MakeSite(FIntPoint(18, 18), 6, 10) }), FIntPoint(20, 20)));
		});

		It("stays off cliff tops unless the type allows them", [this]()
		{
			const auto MakeCliff = []()
			{
				FTileGrid Grid = MakeGrass(6, 3);
				SetHeights(Grid, { TEXT("111000"), TEXT("111000"), TEXT("111000") });
				return Grid;
			};

			FTileGrid Grid = MakeCliff();
			const TArray<FTileResource> Resources = Run(Grid, MakePass({ MakeType(TEXT("Tree"), 1.f) }));
			for (int32 Y = 0; Y < 3; ++Y)
			{
				TestFalse(FString::Printf(TEXT("Cliff top (2, %d) free"), Y), HasResourceAt(Resources, FIntPoint(2, Y)));
				TestTrue(FString::Printf(TEXT("Cliff foot (3, %d) used"), Y), HasResourceAt(Resources, FIntPoint(3, Y)));
			}

			UResourceTypeData* Hanging = MakeType(TEXT("Vine"), 1.f);
			Hanging->bAvoidCliffEdges = false;
			FTileGrid Other = MakeCliff();
			TestTrue(TEXT("Allowed on the edge"), HasResourceAt(Run(Other, MakePass({ Hanging })), FIntPoint(2, 1)));
		});

		It("clears the fewest resources that join a kept site to the roads", [this]()
		{
			// A site at the west end, a road down the east edge, trees everywhere in between.
			const auto MakeField = []()
			{
				FTileGrid Grid = MakeGrass(20, 9);
				for (int32 Y = 0; Y < 9; ++Y) Grid.ApplyMutation(FIntPoint(19, Y), FTileMutation().SetType(ETileType::Road));
				return Grid;
			};
			const TArray<FTileFarmSite> Sites = { MakeSite(FIntPoint(0, 0), 6, 100) };
			const int32 Eligible = 20 * 9 - 9 - 36;

			FTileGrid Grid = MakeField();
			const TArray<FTileResource> Resources = Run(Grid, MakePass({ MakeType(TEXT("Tree"), 1.f) }), Sites);
			TestTrue(TEXT("The site reaches the road"), ReachFromRoads(Grid, Resources)[0]);
			// The plot ends at X = 5 and the road starts at X = 19: 13 trees in a row are the fewest in the way.
			TestEq(*this, TEXT("Resources kept"), Resources.Num(), Eligible - 13);
			TestEq(*this, TEXT("Cleared tiles are not occupied"), CountOccupied(Grid), Resources.Num());

			UResourceTypeData* Forage = MakeType(TEXT("Forage"), 1.f);
			Forage->bBlocksMovement = false;
			FTileGrid ForageGrid = MakeField();
			TestEq(*this, TEXT("Resources that do not block stay"), Run(ForageGrid, MakePass({ Forage }), Sites).Num(), Eligible);
		});

		It("leaves a site that could not reach a road before as it is", [this]()
		{
			FTileGrid Grid = MakeGrass(20, 9);
			for (int32 Y = 0; Y < 9; ++Y)
			{
				Grid.ApplyMutation(FIntPoint(19, Y), FTileMutation().SetType(ETileType::Road));
				Grid.ApplyMutation(FIntPoint(10, Y), FTileMutation().SetType(ETileType::Water).SetBiome(EBiomeType::Water));
			}
			const TArray<FTileResource> Resources = Run(Grid, MakePass({ MakeType(TEXT("Tree"), 1.f) }), { MakeSite(FIntPoint(0, 0), 6, 100) });
			TestEq(*this, TEXT("Nothing cleared"), Resources.Num(), 20 * 9 - 9 - 9 - 36);
		});

		It("keeps the earlier types where they were when a type is added", [this]()
		{
			UResourceTypeData* Tree = MakeType(TEXT("Tree"), 0.3f, 2);
			FTileGrid Alone = MakeGrass(24, 24);
			const TArray<FTileResource> TreesAlone = Run(Alone, MakePass({ Tree }));

			FTileGrid Both = MakeGrass(24, 24);
			TArray<FTileResource> TreesWithRocks = Run(Both, MakePass({ Tree, MakeType(TEXT("Rock"), 0.3f, 2) }));
			TreesWithRocks.RemoveAll([Tree](const FTileResource& Resource) { return Resource.Type != Tree; });
			TestTrue(TEXT("Same trees"), SameResources(TreesAlone, TreesWithRocks));
		});
	});

	Describe("the pipeline with resources", [this]()
	{
		It("gives the same resources for the same seed and others for another", [this]()
		{
			const FGenerated First = Generate(42, FIntPoint(64, 64));
			const FGenerated Second = Generate(42, FIntPoint(64, 64));
			const FGenerated Other = Generate(43, FIntPoint(64, 64));
			TestTrue(TEXT("Some placed"), First.Resources.Num() > 0);
			TestTrue(TEXT("Same seed, same resources"), SameResources(First.Resources, Second.Resources));
			TestFalse(TEXT("Another seed, other resources"), SameResources(First.Resources, Other.Resources));
		});

		It("leaves every map's rules intact", [this]()
		{
			for (int32 Seed = 1; Seed <= 4; ++Seed)
			{
				const FGenerated Map = Generate(Seed, FIntPoint(96, 96));
				const FString Prefix = FString::Printf(TEXT("Seed %d: "), Seed);
				const FFarmSiteSettings Settings = MakeTestSiteSettings();

				// Only the Occupied flag differs from the map without resources.
				bool bOnlyFlags = true;
				for (int32 Index = 0; Index < Map.Grid.GetLayout().NumTiles(); ++Index)
				{
					FTileData Tile = Map.Grid.GetTiles()[Index];
					Tile.Flags = Map.GridWithoutResources.GetTiles()[Index].Flags;
					bOnlyFlags &= Tile == Map.GridWithoutResources.GetTiles()[Index];
				}
				TestTrue(Prefix + TEXT("only the Occupied flag changes"), bOnlyFlags);

				for (const FTileResource& Resource : Map.Resources)
				{
					const FTileData& Tile = Map.Grid.GetTile(Resource.Tile);
					const bool bAllowed = !Tile.IsWater() && Tile.Type != ETileType::Road && Tile.Type != ETileType::Farmland && !Tile.IsSlope();
					const bool bOnGoodSite = Map.Sites.ContainsByPredicate([&](const FTileFarmSite& Site) { return Site.IsGood(Settings) && Site.Contains(Resource.Tile); });
					if (!bAllowed || bOnGoodSite)
					{
						AddError(Prefix + FString::Printf(TEXT("resource on a forbidden tile %s"), *ToTestString(Resource.Tile)));
						break;
					}
				}

				const TArray<bool> Before = ReachFromRoads(Map.GridWithoutResources, {});
				const TArray<bool> After = ReachFromRoads(Map.Grid, Map.Resources);
				for (const FTileFarmSite& Site : Map.Sites)
				{
					if (!Site.IsGood(Settings)) continue;
					const int32 Index = Map.Grid.GetLayout().ToIndex(Site.Min);
					TestTrue(Prefix + FString::Printf(TEXT("site %s still reaches a road"), *ToTestString(Site.Min)), !Before[Index] || After[Index]);
				}
			}
		});
	});

	Describe("UResourceSubsystem", [this]()
	{
		It("takes over the generated resources", [this]()
		{
			FResourceWorld World = MakeResourceWorld({ FIntPoint(1, 1), FIntPoint(4, 2) });
			TestEq(*this, TEXT("Count"), World.Resources->NumResources(), 2);
			const FTileResource* Found = World.Resources->FindResource(FIntPoint(4, 2));
			TestTrue(TEXT("Found with its type"), Found && Found->Type == World.Tree);
			TestTrue(TEXT("Remembered as generated"), World.Resources->WasGenerated(FIntPoint(1, 1)));
			TestFalse(TEXT("Nothing elsewhere"), World.Resources->HasResource(FIntPoint(0, 0)));
		});

		It("removes a resource and frees its tile", [this]()
		{
			FResourceWorld World = MakeResourceWorld({ FIntPoint(2, 2) });
			int32 Changes = 0;
			World.Resources->OnResourcesChanged.AddLambda([&Changes](TConstArrayView<FIntPoint> Tiles) { Changes += Tiles.Num(); });

			TestTrue(TEXT("Removed"), World.Resources->RemoveResource(FIntPoint(2, 2), MakeGameplayContext()));
			TestFalse(TEXT("Gone"), World.Resources->HasResource(FIntPoint(2, 2)));
			TestFalse(TEXT("Tile free"), World.Tiles->GetGrid().GetTile(FIntPoint(2, 2)).HasFlag(ETileFlags::Occupied));
			TestTrue(TEXT("Still known as generated"), World.Resources->WasGenerated(FIntPoint(2, 2)));
			TestEq(*this, TEXT("One change reported"), Changes, 1);
			TestFalse(TEXT("Nothing to remove twice"), World.Resources->RemoveResource(FIntPoint(2, 2), MakeGameplayContext()));
		});

		It("adds a resource only where one can stand", [this]()
		{
			FResourceWorld World = MakeResourceWorld({ FIntPoint(2, 2) });
			World.Tiles->MutateTile(FIntPoint(5, 5), FTileMutation().SetType(ETileType::Water), MakeGameplayContext());
			World.Tiles->MutateTile(FIntPoint(6, 5), FTileMutation().SetType(ETileType::Road), MakeGameplayContext());
			World.Tiles->MutateTile(FIntPoint(7, 5), FTileMutation().SetSlope(1), MakeGameplayContext());
			World.Tiles->MutateTile(FIntPoint(0, 5), FTileMutation().SetFlag(ETileFlags::Occupied, true), MakeGameplayContext());

			TestFalse(TEXT("Not on another resource"), World.Resources->AddResource(MakeResource(FIntPoint(2, 2), World.Tree), MakeGameplayContext()));
			TestFalse(TEXT("Not on water"), World.Resources->AddResource(MakeResource(FIntPoint(5, 5), World.Tree), MakeGameplayContext()));
			TestFalse(TEXT("Not on a road"), World.Resources->AddResource(MakeResource(FIntPoint(6, 5), World.Tree), MakeGameplayContext()));
			TestFalse(TEXT("Not on a slope"), World.Resources->AddResource(MakeResource(FIntPoint(7, 5), World.Tree), MakeGameplayContext()));
			TestFalse(TEXT("Not on an occupied tile"), World.Resources->AddResource(MakeResource(FIntPoint(0, 5), World.Tree), MakeGameplayContext()));
			TestFalse(TEXT("Not without a type"), World.Resources->AddResource(MakeResource(FIntPoint(3, 3), nullptr), MakeGameplayContext()));

			TestTrue(TEXT("On free grass"), World.Resources->AddResource(MakeResource(FIntPoint(3, 3), World.Tree), MakeGameplayContext()));
			TestTrue(TEXT("Tile occupied"), World.Tiles->GetGrid().GetTile(FIntPoint(3, 3)).HasFlag(ETileFlags::Occupied));
			TestTrue(TEXT("Kept"), World.Resources->HasResource(FIntPoint(3, 3)));
			TestFalse(TEXT("Not generated"), World.Resources->WasGenerated(FIntPoint(3, 3)));
		});

		It("drops a resource whose tile can no longer hold it", [this]()
		{
			FResourceWorld World = MakeResourceWorld({ FIntPoint(1, 1), FIntPoint(2, 1), FIntPoint(3, 1) });
			World.Tiles->MutateTile(FIntPoint(1, 1), FTileMutation().SetType(ETileType::Farmland), MakeGameplayContext());
			World.Tiles->MutateTile(FIntPoint(2, 1), FTileMutation().SetFlag(ETileFlags::Occupied, false), MakeGameplayContext());
			World.Tiles->MutateTile(FIntPoint(3, 1), FTileMutation().SetMoisture(70), MakeGameplayContext());

			TestFalse(TEXT("Turned to farmland"), World.Resources->HasResource(FIntPoint(1, 1)));
			TestFalse(TEXT("No longer occupied"), World.Resources->HasResource(FIntPoint(2, 1)));
			TestTrue(TEXT("Other changes keep it"), World.Resources->HasResource(FIntPoint(3, 1)));
		});

		It("forgets everything when the map is dropped or replaced", [this]()
		{
			FResourceWorld World = MakeResourceWorld({ FIntPoint(1, 1) });
			int32 Resets = 0;
			World.Resources->OnResourcesReset.AddLambda([&Resets]() { ++Resets; });
			World.Tiles->ClearWorld();
			TestEq(*this, TEXT("No resources"), World.Resources->NumResources(), 0);
			TestFalse(TEXT("Nothing generated"), World.Resources->WasGenerated(FIntPoint(1, 1)));
			TestEq(*this, TEXT("Reset reported"), Resets, 1);

			World.Resources->SetGeneratedResources({ MakeResource(FIntPoint(1, 1), World.Tree) });
			World.Tiles->SetGrid(MakeGrass(4, 4));
			TestEq(*this, TEXT("New map, none left"), World.Resources->NumResources(), 0);
		});
	});

	Describe("ResourceLooks::MakeInstanceTransform", [this]()
	{
		It("stands the mesh on the tile's surface, centred, whatever its pivot", [this]()
		{
			const FTileGridLayout Layout = MakeLayout(8, 8);
			FTileData Tile;
			Tile.Type = ETileType::Grass;
			Tile.Height = 2;

			// A shape with its pivot in the middle, 1 m across, drawn twice as tall.
			const FBox Bounds(FVector(-50.0), FVector(50.0));
			const FTransform Transform = ResourceLooks::MakeInstanceTransform(Layout, Tile, MakeResource(FIntPoint(3, 4), nullptr, 5), Bounds, FVector(1.0, 1.0, 2.0));
			const FVector Base = Transform.TransformPosition(FVector(0.0, 0.0, -50.0));
			const FVector Expected = Layout.TileCenter(FIntPoint(3, 4), 2);
			TestTrue(FString::Printf(TEXT("Base %s on the tile's top %s"), *Base.ToString(), *Expected.ToString()), Base.Equals(Expected, 0.01));
			TestTrue(TEXT("Scaled by the base scale"), Transform.GetScale3D().Equals(FVector(1.0, 1.0, 2.0), 0.001));
		});

		It("turns and scales by the resource's seed", [this]()
		{
			const FTileGridLayout Layout = MakeLayout(8, 8);
			FTileData Tile;
			Tile.Type = ETileType::Grass;
			UResourceTypeData* Type = MakeType(TEXT("Rock"), 1.f);
			Type->ScaleRange = FVector2D(0.5, 1.5);
			const FBox Bounds(FVector(-50.0, -50.0, 0.0), FVector(50.0, 50.0, 100.0));

			const FTransform A = ResourceLooks::MakeInstanceTransform(Layout, Tile, MakeResource(FIntPoint(1, 1), Type, 11), Bounds, FVector::OneVector);
			const FTransform Again = ResourceLooks::MakeInstanceTransform(Layout, Tile, MakeResource(FIntPoint(1, 1), Type, 11), Bounds, FVector::OneVector);
			const FTransform Other = ResourceLooks::MakeInstanceTransform(Layout, Tile, MakeResource(FIntPoint(1, 1), Type, 12), Bounds, FVector::OneVector);
			TestTrue(TEXT("Same seed, same transform"), A.Equals(Again));
			TestFalse(TEXT("Another seed, another transform"), A.Equals(Other));
			TestTrue(TEXT("Scale within the range"), A.GetScale3D().X >= 0.5 && A.GetScale3D().X <= 1.5);
		});
	});

	Describe("TileInfo::Describe with a resource", [this]()
	{
		It("names the resource, or says something stands there", [this]()
		{
			FTileData Tile;
			Tile.Type = ETileType::Grass;
			Tile.Flags = static_cast<uint8>(ETileFlags::Occupied);

			UResourceTypeData* Oak = MakeType(TEXT("Oak"), 1.f);
			Oak->DisplayName = FText::FromString(TEXT("Oak tree"));
			const FTileResource Tree = MakeResource(FIntPoint::ZeroValue, Oak);
			const FTileDescription WithTree = TileInfo::Describe(Tile, nullptr, &Tree);
			TestTrue(TEXT("Names the tree"), HasLine(WithTree, TEXT("Oak tree stands here")));
			TestFalse(TEXT("No vague line with a resource"), HasLine(WithTree, TEXT("Something stands here")));

			UResourceTypeData* Berries = MakeType(TEXT("Berries"), 1.f);
			Berries->bBlocksMovement = false;
			const FTileResource Forage = MakeResource(FIntPoint::ZeroValue, Berries);
			TestTrue(TEXT("The id without a name; forage grows"), HasLine(TileInfo::Describe(Tile, nullptr, &Forage), TEXT("Berries grows here")));

			TestTrue(TEXT("Occupied without a resource: a station"), HasLine(TileInfo::Describe(Tile, nullptr), TEXT("Something stands here")));
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
