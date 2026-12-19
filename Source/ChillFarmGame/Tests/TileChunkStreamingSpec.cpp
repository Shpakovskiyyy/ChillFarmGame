// Specs for building chunks on worker threads: the mesh made from a copied window of tiles is the one the
// whole map gives, drawing in steps ends with the same ground as drawing at once, and maps and tiles may
// change while meshes are being computed.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileChunkMesh.h"
#include "TileTestUtils.h"
#include "TileVisualGrid.h"
#include "TileWorldSubsystem.h"
#include "TilesVisualDataSet.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Math/RandomStream.h"

using namespace TileTestUtils;

namespace TileChunkStreamingSpecPrivate
{
	constexpr int32 ChunkSize = 16;

	// Every tile on its own: types, levels, slopes and flags change from each tile to the next, so reading
	// a wrong tile shows.
	FTileGrid MakeNoise(const FIntPoint& InSize, int32 InSeed)
	{
		auto Grid = FTileGrid(MakeLayout(InSize.X, InSize.Y, FVector(500.0, -1200.0, 300.0)));
		const FRandomStream Random(InSeed);
		const ETileType Types[] = { ETileType::Grass, ETileType::Dirt, ETileType::Sand, ETileType::Rock, ETileType::Water };
		for (int32 Index = 0; Index < Grid.GetLayout().NumTiles(); ++Index)
		{
			const auto Type = Types[Random.RandHelper(UE_ARRAY_COUNT(Types))];
			auto Mutation = FTileMutation().SetType(Type).SetHeight(static_cast<uint8>(Random.RandRange(0, 9)));
			if (Type != ETileType::Water && Random.RandHelper(3) == 0)
			{
				Mutation.SetSlope(TileData::MakeEdgeSlope(FTileGrid::GetCardinalOffsets()[Random.RandHelper(4)]));
			}
			Mutation.SetFlag(ETileFlags::Watered, Random.RandHelper(4) == 0);
			Grid.ApplyMutation(Grid.GetLayout().ToTile(Index), Mutation);
		}
		return Grid;
	}

	FTileTerrainPalette MakePalette(bool bInRegions)
	{
		FTileTerrainPalette Palette;
		Palette.bRegions = bInRegions;
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(Palette.Types); ++Index)
		{
			Palette.Types[Index] = FLinearColor(0.1f * (Index % 10), 0.5f, 1.f - 0.1f * (Index % 10));
			Palette.WateredTypes[Index] = Palette.Types[Index] * 0.5f;
		}
		return Palette;
	}

	bool AreSame(const FProcMeshSection& InA, const FProcMeshSection& InB)
	{
		if (!TileChunkMesh::HasSameShape(InA, InB) || InA.bEnableCollision != InB.bEnableCollision) return false;
		if (InA.SectionLocalBox.IsValid != InB.SectionLocalBox.IsValid) return false;
		if (InA.SectionLocalBox.IsValid && !(InA.SectionLocalBox == InB.SectionLocalBox)) return false;
		for (int32 Index = 0; Index < InA.ProcVertexBuffer.Num(); ++Index)
		{
			const auto& A = InA.ProcVertexBuffer[Index];
			const auto& B = InB.ProcVertexBuffer[Index];
			if (A.Normal != B.Normal || A.Color != B.Color || A.UV0 != B.UV0 || A.UV1 != B.UV1) return false;
			if (A.UV2 != B.UV2 || A.UV3 != B.UV3 || A.Tangent.TangentX != B.Tangent.TangentX) return false;
		}
		return true;
	}

	// A game world with a visual grid that uses the real tile art, and a tile world of its own.
	struct FDrawnWorld
	{
		UWorld* World = nullptr;
		UTileWorldSubsystem* Tiles = nullptr;
		ATileVisualGrid* Visuals = nullptr;

		FDrawnWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, /*bInformEngineOfWorld*/ false, TEXT("ChunkStreamingSpec"));
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			Tiles = NewObject<UTileWorldSubsystem>(World);
			Visuals = World->SpawnActor<ATileVisualGrid>();
			Visuals->TilesVisualSet = LoadObject<UTilesVisualDataSet>(nullptr, TEXT("/Game/ChillFarmGame/GenerationTest/DA_Tiles_Visuals.DA_Tiles_Visuals"));
			Visuals->StreamRadius = 2500.f;
		}

		~FDrawnWorld()
		{
			Visuals->Destroy();
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(/*bInformEngineOfWorld*/ false);
		}

		FVector GetMiddle() const { return Tiles->GetLayout().GetWorldBounds(0).GetCenter(); }

		// In small steps, as behind the loading screen. Returns how many it took.
		int32 DrawInSteps(bool bInRegions = false)
		{
			Visuals->BeginRebuild(*Tiles, ChunkSize, bInRegions, GetMiddle());
			return FinishDrawing();
		}

		int32 FinishDrawing()
		{
			int32 Steps = 1;
			float Fraction;
			for (; Steps < 10000 && !Visuals->ContinueRebuild(1.0, Fraction); ++Steps) FPlatformProcess::Sleep(0.001f);
			return Steps;
		}

		// Frames of streaming until nothing is being computed.
		bool Stream()
		{
			for (int32 Frame = 0; Frame < 5000; ++Frame)
			{
				Visuals->UpdateStreaming();
				if (!Visuals->IsComputing()) return true;
				FPlatformProcess::Sleep(0.001f);
			}
			return false;
		}

		// The ground of a chunk as drawn.
		const FProcMeshSection* FindGround(const FIntPoint& InChunk) const
		{
			auto* Terrain = Visuals->FindTerrain(InChunk);
			return Terrain ? Terrain->GetProcMeshSection(0) : nullptr;
		}
	};

	TMap<FIntPoint, FProcMeshSection> CopyGrounds(const FDrawnWorld& InWorld)
	{
		TMap<FIntPoint, FProcMeshSection> Result;
		const auto Size = InWorld.Tiles->GetLayout().Size;
		for (int32 Y = 0; Y * ChunkSize < Size.Y; ++Y)
		{
			for (int32 X = 0; X * ChunkSize < Size.X; ++X)
			{
				if (const auto* Ground = InWorld.FindGround(FIntPoint(X, Y))) Result.Add(FIntPoint(X, Y), *Ground);
			}
		}
		return Result;
	}
}

using namespace TileChunkStreamingSpecPrivate;


BEGIN_DEFINE_SPEC(FTileChunkStreamingSpec, "ChillFarmGame.World.ChunkStreaming", TileTestUtils::SpecFlags)
	// Both maps must show the same chunks with the same ground.
	void TestSameGrounds(const TMap<FIntPoint, FProcMeshSection>& InActual, const TMap<FIntPoint, FProcMeshSection>& InExpected);
END_DEFINE_SPEC(FTileChunkStreamingSpec)

void FTileChunkStreamingSpec::TestSameGrounds(const TMap<FIntPoint, FProcMeshSection>& InActual, const TMap<FIntPoint, FProcMeshSection>& InExpected)
{
	TestTrue(TEXT("Something is drawn"), InExpected.Num() > 4);
	TestEqual(TEXT("Drawn chunks"), InActual.Num(), InExpected.Num());
	for (const auto& [Chunk, Expected] : InExpected)
	{
		const auto* Actual = InActual.Find(Chunk);
		TestTrue(FString::Printf(TEXT("Ground of chunk (%d, %d)"), Chunk.X, Chunk.Y), Actual && AreSame(*Actual, Expected));
	}
}

void FTileChunkStreamingSpec::Define()
{
	Describe("The mesh from copied tiles", [this]()
	{
		It("is bit for bit the one the whole map gives, in every chunk", [this]()
		{
			FTileTerrainShape Extreme;
			Extreme.Softness = 0.6f;
			Extreme.EdgeWobble = 0.3f;
			struct FCase
			{
				const TCHAR* Name;
				FTileTerrainShape Shape;
				float BankDistance;
				bool bRegions;
			};
			const FCase Cases[] = {
				{ TEXT("default"), FTileTerrainShape(), 4.f, false },
				{ TEXT("regions"), FTileTerrainShape(), 4.f, true },
				{ TEXT("softest and furthest banks"), Extreme, 16.f, true },
				{ TEXT("sharpest"), [] { FTileTerrainShape Shape; Shape.Softness = 0.f; Shape.EdgeWobble = 0.f; return Shape; }(), 1.f, true },
			};

			// Not a multiple of the chunk, so the last chunks are cut off.
			const auto Grid = MakeNoise(FIntPoint(75, 53), 11);
			for (const auto& Case : Cases)
			{
				const auto Palette = MakePalette(Case.bRegions);
				for (int32 Y = 0; Y < Grid.GetSize().Y; Y += ChunkSize)
				{
					for (int32 X = 0; X < Grid.GetSize().X; X += ChunkSize)
					{
						const auto First = FIntPoint(X, Y);
						const auto End = (First + FIntPoint(ChunkSize, ChunkSize)).ComponentMin(Grid.GetSize());
						const auto Mesh = TileChunkMesh::Build(TileChunkMesh::MakeInput(Grid, Case.Shape, Palette, First, End, Case.BankDistance));

						// The way the ground was put into its component before workers built it.
						FTileTerrainMesh Ground, Water;
						TileTerrain::BuildChunk(Grid, Case.Shape, Palette, First, End, Ground, Water, Case.BankDistance);
						auto* Component = NewObject<UProceduralMeshComponent>();
						Component->CreateMeshSection_LinearColor(0, Ground.Positions, Ground.Triangles, Ground.Normals,
							Ground.UV0, Ground.UV1, {}, {}, Ground.Colors, {}, /*bCreateCollision*/ true, /*bSRGBConversion*/ false);
						Component->CreateMeshSection_LinearColor(1, Water.Positions, Water.Triangles, Water.Normals,
							Water.UV0, Water.UV1, {}, {}, Water.Colors, {}, /*bCreateCollision*/ false, /*bSRGBConversion*/ false);

						const auto What = FString::Printf(TEXT("%s, chunk at (%d, %d): "), Case.Name, X, Y);
						TestTrue(What + TEXT("has ground"), !Mesh.Ground.ProcIndexBuffer.IsEmpty());
						TestTrue(What + TEXT("has water"), !Mesh.Water.ProcIndexBuffer.IsEmpty());
						TestTrue(What + TEXT("ground"), AreSame(Mesh.Ground, *Component->GetProcMeshSection(0)));
						TestTrue(What + TEXT("water"), AreSame(Mesh.Water, *Component->GetProcMeshSection(1)));
					}
				}
			}
		});

		It("does not see changes made to the map after the copy", [this]()
		{
			auto Grid = MakeNoise(FIntPoint(48, 48), 3);
			const auto First = FIntPoint(16, 16);
			const auto End = FIntPoint(32, 32);
			const auto Input = TileChunkMesh::MakeInput(Grid, FTileTerrainShape(), MakePalette(false), First, End, 4.f);
			const auto Before = TileChunkMesh::Build(Input);
			for (int32 X = 16; X < 32; ++X) Grid.ApplyMutation(FIntPoint(X, 20), FTileMutation().SetType(ETileType::Grass).SetHeight(30));
			TestTrue(TEXT("Same ground"), AreSame(TileChunkMesh::Build(Input).Ground, Before.Ground));
		});

		It("keeps its shape when a tile is tilled or watered, and not when it is raised", [this]()
		{
			auto Grid = FTileGrid(MakeLayout(32, 32));
			for (int32 Index = 0; Index < Grid.GetLayout().NumTiles(); ++Index)
			{
				Grid.ApplyMutation(Grid.GetLayout().ToTile(Index), FTileMutation().SetType(ETileType::Grass).SetHeight(2));
			}
			const auto Build = [&Grid]()
			{
				return TileChunkMesh::Build(TileChunkMesh::MakeInput(Grid, FTileTerrainShape(), MakePalette(false), { 0, 0 }, { 16, 16 }, 4.f)).Ground;
			};
			const auto Grass = Build();
			Grid.ApplyMutation({ 5, 5 }, FTileMutation().SetType(ETileType::Farmland).SetFlag(ETileFlags::Watered, true));
			const auto Tilled = Build();
			TestTrue(TEXT("Same shape"), TileChunkMesh::HasSameShape(Grass, Tilled));
			TestFalse(TEXT("Other colours"), AreSame(Grass, Tilled));

			Grid.ApplyMutation({ 5, 5 }, FTileMutation().SetHeight(3));
			TestFalse(TEXT("Raised"), TileChunkMesh::HasSameShape(Tilled, Build()));
		});
	});

	Describe("Drawing in steps", [this]()
	{
		for (const auto bRegions : { false, true })
		{
			It(bRegions ? TEXT("ends with the ground drawing at once gives, with distant ground") : TEXT("ends with the ground drawing at once gives"), [this, bRegions]()
			{
				FDrawnWorld World;
				World.Tiles->SetGrid(MakeNoise(FIntPoint(160, 160), 5));
				World.Visuals->SetViewFocus(World.GetMiddle());
				World.Visuals->BeginRebuild(*World.Tiles, ChunkSize, bRegions, World.GetMiddle());
				float Fraction;
				while (!World.Visuals->ContinueRebuild(UE_DOUBLE_BIG_NUMBER, Fraction)) {}
				const auto AtOnce = CopyGrounds(World);

				const int32 Steps = World.DrawInSteps(bRegions);
				TestTrue(TEXT("Took more than one step"), Steps > 1);
				TestSameGrounds(CopyGrounds(World), AtOnce);
			});
		}

		It("starts over on another map while meshes are being computed", [this]()
		{
			FDrawnWorld World;
			World.Tiles->SetGrid(MakeNoise(FIntPoint(160, 160), 5));
			World.DrawInSteps();
			const auto Expected = CopyGrounds(World);

			World.Tiles->SetGrid(MakeNoise(FIntPoint(96, 208), 6));
			World.Visuals->BeginRebuild(*World.Tiles, ChunkSize, false, World.GetMiddle());
			float Fraction;
			World.Visuals->ContinueRebuild(0.01, Fraction);
			TestTrue(TEXT("Computing"), World.Visuals->IsComputing());

			World.Tiles->ClearWorld();
			TestFalse(TEXT("Cancelled with the map"), World.Visuals->IsComputing());
			TestTrue(TEXT("Nothing left to draw"), World.Visuals->ContinueRebuild(1.0, Fraction));
			TestEqual(TEXT("Nothing drawn"), CopyGrounds(World).Num(), 0);

			World.Tiles->SetGrid(MakeNoise(FIntPoint(160, 160), 5));
			World.DrawInSteps();
			TestSameGrounds(CopyGrounds(World), Expected);
		});

		It("goes away safely with meshes still being computed", [this]()
		{
			FDrawnWorld World;
			World.Tiles->SetGrid(MakeNoise(FIntPoint(160, 160), 5));
			World.Visuals->BeginRebuild(*World.Tiles, ChunkSize, false, World.GetMiddle());
			float Fraction;
			World.Visuals->ContinueRebuild(0.01, Fraction);
			TestTrue(TEXT("Computing"), World.Visuals->IsComputing());
		});
	});

	Describe("Changing tiles", [this]()
	{
		It("redraws a tilled tile in the same component", [this]()
		{
			FDrawnWorld World;
			World.Tiles->SetGrid(MakeNoise(FIntPoint(160, 160), 5));
			World.DrawInSteps();
			TestTrue(TEXT("Nothing left to compute"), World.Stream());

			// Land on one level with everything around it stays the same shape.
			const auto Chunk = FIntPoint(5, 5);
			const auto Tile = Chunk * ChunkSize + FIntPoint(7, 7);
			World.Tiles->MutateTile(Tile, FTileMutation().SetType(ETileType::Grass).SetHeight(4).SetSlope(0), FTileChangeContext());
			TestTrue(TEXT("Levelled"), World.Stream());
			const auto* Terrain = World.Visuals->FindTerrain(Chunk);
			const auto Before = *World.FindGround(Chunk);

			World.Tiles->MutateTile(Tile, FTileMutation().SetType(ETileType::Farmland), FTileChangeContext());
			TestTrue(TEXT("Keeps the old ground until then"), World.FindGround(Chunk) && AreSame(*World.FindGround(Chunk), Before));
			TestTrue(TEXT("Tilled"), World.Stream());
			TestTrue(TEXT("The same component"), World.Visuals->FindTerrain(Chunk) == Terrain);
			TestFalse(TEXT("Other colours"), AreSame(*World.FindGround(Chunk), Before));
		});

		It("shows the last of several quick changes", [this]()
		{
			FDrawnWorld World;
			World.Tiles->SetGrid(MakeNoise(FIntPoint(160, 160), 5));
			World.DrawInSteps();
			World.Stream();

			// In a drawn chunk, across a chunk border, with frames in between.
			for (int32 Level = 1; Level <= 6; ++Level)
			{
				World.Tiles->MutateTile({ 80, 85 }, FTileMutation().SetType(ETileType::Rock).SetHeight(static_cast<uint8>(Level)).SetSlope(0), FTileChangeContext());
				if (Level % 2 == 0) World.Visuals->UpdateStreaming();
			}
			TestTrue(TEXT("Settled"), World.Stream());
			const auto Shown = CopyGrounds(World);
			World.DrawInSteps();
			TestSameGrounds(Shown, CopyGrounds(World));
		});
	});

	Describe("Streaming", [this]()
	{
		It("has solid ground around the focus in the first frame, wherever it jumps", [this]()
		{
			FDrawnWorld World;
			World.Tiles->SetGrid(MakeNoise(FIntPoint(320, 320), 8));
			World.DrawInSteps();
			for (const auto& Tile : { FIntPoint(24, 24), FIntPoint(300, 40), FIntPoint(160, 300) })
			{
				const auto Focus = World.Tiles->GetLayout().TileCenter(Tile, 0);
				World.Visuals->SetStartFocus(Focus);
				World.Visuals->UpdateStreaming();
				TestTrue(FString::Printf(TEXT("Solid at (%d, %d)"), Tile.X, Tile.Y), World.Visuals->IsSolidAround(Focus));
			}

			// What was left behind is dropped, and what is in range arrives.
			World.Stream();
			for (int32 Frame = 0; Frame < 500 && !World.Visuals->IsSettled(); ++Frame)
			{
				World.Visuals->UpdateStreaming();
				FPlatformProcess::Sleep(0.001f);
			}
			TestTrue(TEXT("Settled"), World.Visuals->IsSettled());
			TestNull(TEXT("Nothing at the first place"), World.Visuals->FindTerrain({ 1, 1 }));
		});
	});
}

#endif
