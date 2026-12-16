#include "Generation/TileGenerationPasses.h"

#include "Generation/TileGenerationContext.h"
#include "RegionRules.h"
#include "TileAlgorithms.h"
#include "TileMoisture.h"
#include "TileReachability.h"
#include "TileNoiseContext.h"
#include "BiomeTypeData.h"
#include "BiomeTypeDataSet.h"
#include "TilesGenerationRuleSet.h"


namespace
{
	float Perlin01(const FVector2D& InPoint)
	{
		return FMath::Clamp(FMath::PerlinNoise2D(InPoint) * 0.5f + 0.5f, 0.f, 1.f);
	}

	const UBiomeTypeData* FindBiome(const FTileGenerationContext& Context, EBiomeType InType)
	{
		return Context.Biomes ? Context.Biomes->FindBiome(InType) : nullptr;
	}

	// Whether both corners of the tile's edge towards InOffset are at InLevel.
	bool IsEdgeAtLevel(const FTileData& InTile, const FIntPoint& InOffset, int32 InLevel)
	{
		ETileCorner First, Second;
		TileData::GetEdgeCorners(InOffset, First, Second);
		return TileData::GetCornerLevel(InTile, First) == InLevel && TileData::GetCornerLevel(InTile, Second) == InLevel;
	}

	bool CanChangeShape(const FTileData& InTile)
	{
		return TileReachability::IsWalkable(InTile) && !InTile.HasFlag(ETileFlags::Occupied);
	}
}


/* Regions */

void URegionLayoutPass::Execute(FTileGenerationContext& Context) const
{
	Context.Regions = RegionRules::Generate(Context.GetLayout(), Context.MakeStream(RegionRules::LayoutSalt),
		Meadow, Mountains);
}

void UMeadowFarmPass::Execute(FTileGenerationContext& Context) const
{
	if (!Context.Regions.IsEnabled()) return;

	const auto IsMeadowPlot = [&Context](const FIntPoint& Min)
	{
		const int32 Size = FMath::Max(2, Context.FarmSiteSettings.PlotSize);
		const auto* First = Context.Grid.FindTile(Min);
		if (!First || !Context.Grid.Contains(Min + FIntPoint(Size - 1, Size - 1))) return false;
		for (int32 Y = Min.Y; Y < Min.Y + Size; ++Y)
		{
			for (int32 X = Min.X; X < Min.X + Size; ++X)
			{
				const auto Tile = FIntPoint(X, Y);
				const auto& Data = Context.Grid.GetTile(Tile);
				if (Context.Regions.MeadowWeight(Context.ToIndex(Tile)) < 0.9f) return false;
				if (!TileFarmSites::IsFlatLand(Data) || Data.Height != First->Height) return false;
			}
		}
		return true;
	};

	if (IsMeadowPlot(Context.ChosenFarmSite)) return;
	Context.ChosenFarmSite = FIntPoint::NoneValue;
	for (const auto& Site : Context.FarmSites)
	{
		if (!IsMeadowPlot(Site.Min)) continue;
		Context.ChosenFarmSite = Site.Min;
		return;
	}
}


void URegionalTreesPass::Execute(FTileGenerationContext& Context) const
{
	if (!Context.Regions.IsEnabled()) return;

	// The starter resource set identifies its trees by their stable save ids.
	static const FName Oak(TEXT("Oak"));
	static const FName Pine(TEXT("Pine"));
	Context.Resources.RemoveAll([&](const FTileResource& Resource)
	{
		const auto Id = Resource.Type->GetResourceId();
		if (Id != Oak && Id != Pine) return false;
		const int32 Index = Context.ToIndex(Resource.Tile);
		const auto& Tile = Context.Grid.GetTiles()[Index];
		const auto Weight = Context.Regions.MountainWeight[Index];
		// Thin clumps towards the open valley rather than ending the forest in a wall.
		const auto Density = FMath::SmoothStep(0.55f, 0.95f, Weight);
		const auto Roll = static_cast<uint32>(Resource.Seed) * (1.0 / 4294967296.0);
		if (TileData::GetTopLevel(Tile) <= RegionRules::TreeLine && Roll < Density
			&& (Id == Pine || Tile.Height < 8)) return false;

		Context.Mutate(Resource.Tile, FTileMutation().SetFlag(ETileFlags::Occupied, false), TEXT("Tree line"));
		return true;
	});
}


/* Terrain */

void UTerrainNoisePass::Execute(FTileGenerationContext& Context) const
{
	const auto& Layout = Context.GetLayout();

	// Every offset comes from the seed, including the detail noise (it used to ignore the seed, so
	// biome borders had the same pattern in every world).
	auto Stream = Context.MakeStream(0x5EED7E44u);
	const auto RandomOffset = [&Stream, this]()
	{
		return FVector2D(Stream.FRandRange(0.f, SeedOffsetRange), Stream.FRandRange(0.f, SeedOffsetRange));
	};
	const FVector2D NoiseOffset = RandomOffset();
	const FVector2D WarpOffset = RandomOffset();
	const FVector2D MoistureOffset = RandomOffset();
	const FVector2D DetailOffset = RandomOffset();
	Context.WaterLevel = WaterLevel;

	for (int32 Y = 0; Y < Layout.Size.Y; ++Y)
	{
		for (int32 X = 0; X < Layout.Size.X; ++X)
		{
			const auto Tile = FIntPoint(X, Y);
			const int32 Index = Context.ToIndex(Tile);

			const auto PX = X * NoiseScale + NoiseOffset.X;
			const auto PY = Y * NoiseScale + NoiseOffset.Y;

			const auto WarpX = FMath::PerlinNoise2D(FVector2D(PX + WarpOffset.X, PY + WarpOffset.Y));
			const auto WarpY = FMath::PerlinNoise2D(FVector2D(PX - WarpOffset.Y, PY + WarpOffset.X));
			const auto Warped = FVector2D(PX + WarpX * WarpStrength, PY + WarpY * WarpStrength);

			const auto Height = Perlin01(Warped);
			const auto Moisture = Perlin01(Warped + MoistureOffset);
			const auto Detail = Perlin01(FVector2D(X * DetailNoiseScale + DetailOffset.X, Y * DetailNoiseScale + DetailOffset.Y));

			// Keep the biome and surface rules in their usual noise range. Regional water comes
			// from the drainage channels, never from thresholding the fine noise.
			const auto bRegional = Context.Regions.IsEnabled();
			Context.HeightField[Index] = bRegional
				? 0.34f + 0.052f * FMath::Min<int32>(10, Context.Regions.Levels[Index]) + 0.12f * Height : Height;
			Context.MoistureField[Index] = Moisture;
			Context.DetailField[Index] = Detail;

			if (bRegional || !(Height <= WaterLevel)) continue;

			Context.Mutate(Tile,
				FTileMutation().SetType(ETileType::Water).SetBiome(EBiomeType::Water).SetMoisture(100).SetHeight(0),
				TEXT("Below water level"));
		}
	}

	// Wet land next to water, once every water tile is marked: the distances need the full map.
	// Water tiles are skipped, so their field keeps the noise value.
	if (WaterMoistureWeight > 0.f)
	{
		TArray<int32> WaterDistance;
		TileMoisture::ComputeWaterDistance(Context.Grid, WaterDistance);

		for (int32 Index = 0; Index < Context.MoistureField.Num(); ++Index)
		{
			if (Context.Grid.GetTiles()[Index].IsWater()) continue;
			Context.MoistureField[Index] = TileMoisture::BlendWithWater(
				Context.MoistureField[Index], WaterDistance[Index], WaterMoistureWeight, WaterMoistureRange);
		}
	}
}


/* Elevation */

void UElevationPass::Execute(FTileGenerationContext& Context) const
{
	const auto& Layout = Context.GetLayout();
	if (Context.Regions.IsEnabled())
	{
		for (int32 Index = 0; Index < Layout.NumTiles(); ++Index)
		{
			Context.Mutate(Layout.ToTile(Index), FTileMutation().SetHeight(Context.Regions.Levels[Index]),
				TEXT("Regional terraces"));
		}
		return;
	}

	for (int32 Index = 0; Index < Layout.NumTiles(); ++Index)
	{
		const auto Tile = Layout.ToTile(Index);
		if (Context.Grid.GetTile(Tile).IsWater())
		{
			// The low lakes from the height noise: one level below the ground.
			Context.Mutate(Tile, FTileMutation().SetHeight(static_cast<uint8>(FMath::Max(BaseLevel - 1, 0))), TEXT("Water below the ground"));
			continue;
		}

		auto Scale = 1.f;
		auto BiomeCap = static_cast<float>(MaxLevel);
		if (Context.Biomes)
		{
			const auto Blend = Context.Biomes->ResolveBiomeBlend(Context.HeightField[Index], Context.MoistureField[Index]);
			if (Blend.Primary)
			{
				// The continuous blend, not the biome the tile ended up with: neighbours across a border
				// change elevation step by step instead of jumping where the dithered border runs.
				const UBiomeTypeData* Secondary = Blend.Secondary ? Blend.Secondary : Blend.Primary;
				Scale = FMath::Lerp(Blend.Primary->ElevationScale, Secondary->ElevationScale, Blend.BlendAlpha);
				BiomeCap = FMath::Lerp(static_cast<float>(Blend.Primary->MaxLevel), static_cast<float>(Secondary->MaxLevel), Blend.BlendAlpha);
			}
		}

		const int32 Cap = FMath::Min(MaxLevel, FMath::RoundToInt32(BiomeCap));
		const auto AboveWater = FMath::Max(Context.HeightField[Index] - Context.WaterLevel, 0.f);
		const int32 Level = FMath::Clamp(FMath::FloorToInt32(AboveWater * Scale / LevelStep), 0, FMath::Max(Cap, 0));
		Context.Mutate(Tile, FTileMutation().SetHeight(static_cast<uint8>(BaseLevel + Level)), TEXT("Elevation from height noise and biome"));
	}
}


/* Lakes and rivers */

int32 ULakesAndRiversPass::GetRiverTarget(int32 InNumTiles) const
{
	// Rounded up, so any density gives a small map at least one river.
	constexpr auto TilesPerDensityArea = 128.0 * 128.0;
	return FMath::CeilToInt32(static_cast<double>(RiverDensity) * InNumTiles / TilesPerDensityArea);
}

int32 ULakesAndRiversPass::PickBankDrop(const FTileGenerationContext& Context, int32 InBodyKey) const
{
	// Its own stream per body, so the choice depends on the seed and the body only.
	const uint32 PassSeed = static_cast<uint32>(Context.MakeStream(0x5B4A7E01u).GetInitialSeed());
	const auto Stream = FRandomStream(static_cast<int32>(HashCombineFast(PassSeed, static_cast<uint32>(InBodyKey))));
	return Stream.FRand() < FlushShoreChance ? 0 : 1;
}

void ULakesAndRiversPass::Execute(FTileGenerationContext& Context) const
{
	const auto& Grid = Context.Grid;
	const auto& Layout = Context.GetLayout();
	const int32 NumTiles = Layout.NumTiles();
	if (NumTiles == 0 || Context.HeightField.Num() != NumTiles) return;

	if (Context.Regions.IsEnabled())
	{
		Context.WaterBody.Init(INDEX_NONE, NumTiles);
		Context.WaterNeverAbove = Context.Regions.Flow;
		for (const auto& Tile : Context.Regions.Water)
		{
			Context.WaterBody[Tile.Index] = Tile.Body;
			Context.Mutate(Layout.ToTile(Tile.Index),
				FTileMutation().SetType(ETileType::Water).SetBiome(EBiomeType::Water)
					.SetMoisture(100).SetHeight(Tile.Level),
				Tile.Body == INDEX_NONE ? FName(TEXT("River")) : FName(TEXT("Fills a basin")));
		}
		return;
	}

	// Priority flood: from the map edge and the existing water inwards, lowest first. Filled[i] is the
	// lowest height at which water on tile i could run off; Downstream[i] is where it runs to (none for
	// the starting tiles). A tiny rise per step keeps water running across flat filled ground.
	constexpr auto FlatRise = 1e-5f;
	TArray<float> Filled;
	Filled.Init(MAX_flt, NumTiles);
	TArray<int32> Downstream;
	Downstream.Init(INDEX_NONE, NumTiles);

	struct FFloodNode
	{
		float Height;
		int32 Index;
		bool operator<(const FFloodNode& Other) const { return Height < Other.Height || (Height == Other.Height && Index < Other.Index); }
	};
	TArray<FFloodNode> Open;
	for (int32 Index = 0; Index < NumTiles; ++Index)
	{
		const auto Tile = Layout.ToTile(Index);
		const auto bEdge = Tile.X == 0 || Tile.Y == 0 || Tile.X == Layout.Size.X - 1 || Tile.Y == Layout.Size.Y - 1;
		if (!bEdge && !Grid.GetTile(Tile).IsWater()) continue;
		Filled[Index] = Context.HeightField[Index];
		Open.HeapPush({ Filled[Index], Index });
	}

	TArray<bool> Done;
	Done.Init(false, NumTiles);
	while (!Open.IsEmpty())
	{
		FFloodNode Node;
		Open.HeapPop(Node, EAllowShrinking::No);
		if (Done[Node.Index]) continue;
		Done[Node.Index] = true;

		const auto Tile = Layout.ToTile(Node.Index);
		for (const auto& Offset : FTileGrid::GetCardinalOffsets())
		{
			const auto Next = Tile + Offset;
			if (!Layout.Contains(Next)) continue;
			const int32 NextIndex = Layout.ToIndex(Next);
			if (Done[NextIndex]) continue;

			const auto Height = FMath::Max(Context.HeightField[NextIndex], Filled[Node.Index] + FlatRise);
			if (Height >= Filled[NextIndex]) continue;
			Filled[NextIndex] = Height;
			Downstream[NextIndex] = Node.Index;
			Open.HeapPush({ Height, NextIndex });
		}
	}

	// Levels of the land as it is before any new water, for banks.
	TArray<int32> LandLevel;
	LandLevel.SetNumUninitialized(NumTiles);
	for (int32 Index = 0; Index < NumTiles; ++Index) LandLevel[Index] = Grid.GetTiles()[Index].Height;

	TArray<bool> IsWater;
	IsWater.SetNumUninitialized(NumTiles);
	for (int32 Index = 0; Index < NumTiles; ++Index) IsWater[Index] = Grid.GetTiles()[Index].IsWater();

	TMap<int32, uint8> NewWater;
	TMap<int32, FName> NewWaterReason;
	const auto LowestLandAround = [&](int32 Index)
	{
		int32 Lowest = MAX_int32;
		const auto Tile = Layout.ToTile(Index);
		for (const auto& Offset : FTileGrid::GetCardinalOffsets())
		{
			const auto Next = Tile + Offset;
			if (!Layout.Contains(Next)) continue;
			const int32 NextIndex = Layout.ToIndex(Next);
			if (!IsWater[NextIndex] && !NewWater.Contains(NextIndex)) Lowest = FMath::Min(Lowest, LandLevel[NextIndex]);
		}
		return Lowest;
	};

	// Bank height of the water body each tile belongs to (see PickBankDrop), -1 for land. Rivers read
	// it where they end.
	TArray<int32> BodyDrop;
	BodyDrop.Init(INDEX_NONE, NumTiles);

	// For Terraces (see FTileGenerationContext::WaterBody and WaterNeverAbove).
	auto& Body = Context.WaterBody;
	Body.Init(INDEX_NONE, NumTiles);
	auto& NeverAbove = Context.WaterNeverAbove;
	NeverAbove.Reset();

	// Seas from the Terrain pass: level with their lowest bank or one below it.
	TMap<int32, uint8> SeaLevels;
	TArray<int32> Group;
	for (int32 Start = 0; Start < NumTiles; ++Start)
	{
		if (!IsWater[Start] || BodyDrop[Start] != INDEX_NONE) continue;

		const int32 Drop = PickBankDrop(Context, Start);
		Group.Reset();
		Group.Add(Start);
		BodyDrop[Start] = Drop;
		Body[Start] = Start;
		for (int32 Head = 0; Head < Group.Num(); ++Head)
		{
			const auto Tile = Layout.ToTile(Group[Head]);
			for (const auto& Offset : FTileGrid::GetCardinalOffsets())
			{
				const auto Next = Tile + Offset;
				if (!Layout.Contains(Next)) continue;
				const int32 NextIndex = Layout.ToIndex(Next);
				if (!IsWater[NextIndex] || BodyDrop[NextIndex] != INDEX_NONE) continue;
				BodyDrop[NextIndex] = Drop;
				Body[NextIndex] = Start;
				Group.Add(NextIndex);
			}
		}

		int32 Bank = MAX_int32;
		for (const int32 Index : Group) Bank = FMath::Min(Bank, LowestLandAround(Index));
		if (Bank == MAX_int32) continue; // Water everywhere: no shore to sit against.
		const auto Surface = static_cast<uint8>(FMath::Max(Bank - Drop, 0));
		for (const int32 Index : Group)
		{
			if (Grid.GetTiles()[Index].Height != Surface) SeaLevels.Add(Index, Surface);
		}
	}

	// Lakes: groups of tiles the flood filled deep enough.
	TArray<bool> Visited;
	Visited.Init(false, NumTiles);
	for (int32 Start = 0; Start < NumTiles; ++Start)
	{
		if (Visited[Start] || IsWater[Start] || Filled[Start] - Context.HeightField[Start] < MinLakeDepth) continue;

		Group.Reset();
		Group.Add(Start);
		Visited[Start] = true;
		for (int32 Head = 0; Head < Group.Num(); ++Head)
		{
			const auto Tile = Layout.ToTile(Group[Head]);
			for (const auto& Offset : FTileGrid::GetCardinalOffsets())
			{
				const auto Next = Tile + Offset;
				if (!Layout.Contains(Next)) continue;
				const int32 NextIndex = Layout.ToIndex(Next);
				if (Visited[NextIndex] || IsWater[NextIndex]
					|| Filled[NextIndex] - Context.HeightField[NextIndex] < MinLakeDepth)
				{
					continue;
				}
				Visited[NextIndex] = true;
				Group.Add(NextIndex);
			}
		}
		if (Group.Num() < MinLakeSize) continue;

		// Level with the lowest bank or one below it, so the surface is flat and never above the land around it.
		const int32 Drop = PickBankDrop(Context, Group[0]);
		int32 Bank = MAX_int32;
		for (const int32 Index : Group) Bank = FMath::Min(Bank, LowestLandAround(Index));
		if (Bank == MAX_int32) Bank = LandLevel[Group[0]];
		const auto Surface = static_cast<uint8>(FMath::Max(Bank - Drop, 0));
		for (const int32 Index : Group)
		{
			NewWater.Add(Index, Surface);
			NewWaterReason.Add(Index, TEXT("Fills a basin"));
			BodyDrop[Index] = Drop;
			Body[Index] = Group[0];
		}
	}
	for (const TPair<int32, uint8>& Entry : NewWater) IsWater[Entry.Key] = true;

	// River sources: high land, in an order the seed picks, apart from each other. Not on the map edge,
	// where water runs off the map at once.
	auto Stream = Context.MakeStream(0x21FE4A11u);
	TArray<int32> Candidates;
	for (int32 Index = 0; Index < NumTiles; ++Index)
	{
		const auto Tile = Layout.ToTile(Index);
		const auto bEdge = Tile.X == 0 || Tile.Y == 0 || Tile.X == Layout.Size.X - 1 || Tile.Y == Layout.Size.Y - 1;
		if (!bEdge && !IsWater[Index] && Context.HeightField[Index] >= SourceMinHeight) Candidates.Add(Index);
	}
	for (int32 Index = Candidates.Num() - 1; Index > 0; --Index) Candidates.Swap(Index, Stream.RandRange(0, Index));

	// Follow every river down to water. Flow counts the rivers through a tile (2 or more after a join),
	// Length the distance from the source, so the river can widen.
	TArray<int32> Flow;
	Flow.Init(0, NumTiles);
	TArray<int32> Length;
	Length.Init(0, NumTiles);
	TArray<int32> Surface;
	Surface.Init(MAX_int32, NumTiles);
	// Candidates are tried in the seed's order until the map has its rivers. A candidate becomes a source
	// only once its river turns out long enough, so a short one does not use up a river.
	const int32 TargetRivers = GetRiverTarget(NumTiles);
	TArray<int32> Sources;
	TArray<TArray<int32>> Rivers;
	TArray<int32> RiverDrops;
	for (const int32 Candidate : Candidates)
	{
		if (Sources.Num() >= TargetRivers) break;
		const auto Tile = Layout.ToTile(Candidate);
		const auto bFarEnough = !Sources.ContainsByPredicate([&](int32 Source)
		{
			const FIntPoint Other = Layout.ToTile(Source);
			return FMath::Max(FMath::Abs(Other.X - Tile.X), FMath::Abs(Other.Y - Tile.Y)) < MinSourceSpacing;
		});
		if (!bFarEnough) continue;

		TArray<int32> Path;
		int32 Current = Candidate;
		int32 OwnLength = 0;
		while (Current != INDEX_NONE && !IsWater[Current])
		{
			Path.Add(Current);
			if (Flow[Current] == 0) ++OwnLength;
			Current = Downstream[Current];
		}
		if (OwnLength < MinRiverLength) continue;

		// The bank height of the lake or sea it ends in, or its own when it runs off the map.
		const int32 Drop = Current != INDEX_NONE && BodyDrop[Current] != INDEX_NONE ? BodyDrop[Current] : PickBankDrop(Context, Candidate);

		int32 Level = MAX_int32;
		for (int32 Step = 0; Step < Path.Num(); ++Step)
		{
			const int32 Index = Path[Step];
			// Never rises downstream, level with the ground here or below it, never above a bank.
			Level = FMath::Min3(Level, LandLevel[Index] - Drop, LowestLandAround(Index));
			Level = FMath::Max(Level, 0);
			Surface[Index] = FMath::Min(Surface[Index], Level);
			Level = Surface[Index];
			++Flow[Index];
			Length[Index] = FMath::Max(Length[Index], Step);
		}
		Sources.Add(Candidate);
		Rivers.Add(MoveTemp(Path));
		RiverDrops.Add(Drop);
	}

	for (int32 RiverIndex = 0; RiverIndex < Rivers.Num(); ++RiverIndex)
	{
		const auto& Path = Rivers[RiverIndex];
		const int32 Drop = RiverDrops[RiverIndex];
		for (int32 Step = 0; Step < Path.Num(); ++Step)
		{
			const int32 Index = Path[Step];
			const auto Level = static_cast<uint8>(Surface[Index]);
			// The next tile down, or the lake or sea the river ends in, is never above this one.
			const int32 Down = Step + 1 < Path.Num() ? Path[Step + 1] : Downstream[Index];
			if (Down != INDEX_NONE) NeverAbove.Emplace(Index, Down);
			if (!NewWater.Contains(Index))
			{
				NewWater.Add(Index, Level);
				NewWaterReason.Add(Index, TEXT("River"));
			}

			const int32 Width = FMath::Min(MaxRiverWidth, 1 + Length[Index] / WidenEvery + (Flow[Index] > 1 ? 1 : 0));
			if (Width <= 1) continue;

			// Widen across the direction of flow: the right bank first, then the left.
			const auto Tile = Layout.ToTile(Index);
			const int32 NextIndex = Step + 1 < Path.Num() ? Path[Step + 1] : Downstream[Index];
			const auto Direction = NextIndex != INDEX_NONE ? Layout.ToTile(NextIndex) - Tile : FIntPoint(1, 0);
			const auto Right = FIntPoint(-Direction.Y, Direction.X);
			for (int32 Extra = 1; Extra < Width; ++Extra)
			{
				const int32 Side = (Extra + 1) / 2;
				const auto Bank = Tile +(Extra % 2 == 1 ? Right * Side : FIntPoint::ZeroValue - Right * Side);
				if (!Layout.Contains(Bank)) continue;
				const int32 BankIndex = Layout.ToIndex(Bank);
				if (IsWater[BankIndex] || NewWater.Contains(BankIndex)) continue;
				// Never above the widened tile's own banks: with a flush river there is no level to spare.
				const int32 BankLevel = FMath::Min3(static_cast<int32>(Level), LandLevel[BankIndex] - Drop, LowestLandAround(BankIndex));
				NewWater.Add(BankIndex, static_cast<uint8>(FMath::Max(BankLevel, 0)));
				NewWaterReason.Add(BankIndex, TEXT("River"));
				NeverAbove.Emplace(Index, BankIndex);
			}
		}
	}

	// Apply in grid order, so the history reads the same for the same seed.
	TArray<int32> Releveled;
	SeaLevels.GetKeys(Releveled);
	Releveled.Sort();
	for (const int32 Index : Releveled)
	{
		Context.Mutate(Layout.ToTile(Index), FTileMutation().SetHeight(SeaLevels[Index]),
			SeaLevels[Index] > Grid.GetTiles()[Index].Height ? FName(TEXT("Level with its shore")) : FName(TEXT("Below its shore")));
	}

	TArray<int32> Changed;
	NewWater.GetKeys(Changed);
	Changed.Sort();
	for (const int32 Index : Changed)
	{
		Context.Mutate(Layout.ToTile(Index),
			FTileMutation().SetType(ETileType::Water).SetBiome(EBiomeType::Water).SetMoisture(100).SetHeight(NewWater[Index]),
			NewWaterReason[Index]);
	}
}


/* Biomes */

FString UBiomeAssignmentPass::GetSetupError(const FTileGenerationContext& Context) const
{
	if (!Context.Biomes || Context.Biomes->BiomeData.IsEmpty())
	{
		return TEXT("No biome data set is assigned, or it has no biomes");
	}
	return FString();
}

void UBiomeAssignmentPass::Execute(FTileGenerationContext& Context) const
{
	if (!Context.Biomes) return;

	const auto& Layout = Context.GetLayout();
	for (int32 Index = 0; Index < Layout.NumTiles(); ++Index)
	{
		const auto Tile = Layout.ToTile(Index);
		if (Context.Grid.GetTile(Tile).IsWater()) continue;

		const auto Height = Context.HeightField[Index];
		const auto Moisture = Context.MoistureField[Index];

		if (Context.Regions.IsEnabled())
		{
			const auto& Regions = Context.Regions;
			const auto bMountain = Regions.MountainWeight[Index] > Context.DetailField[Index];
			const auto& Settings = bMountain ? Regions.Mountains : Regions.Meadow;
			const auto bUpland = bMountain ? Regions.Levels[Index] > RegionRules::TreeLine : Moisture > 0.68f;
			const auto Type = bUpland ? Settings.Upland : Settings.Lowland;
			if (Type != EBiomeType::Water && FindBiome(Context, Type))
			{
				Context.Mutate(Tile, FTileMutation().SetBiome(Type).SetMoisture(TileData::ToPercent(Moisture)),
					TEXT("Region biome"));
				continue;
			}
		}

		// Inside a biome's ranges the biome wins outright. Between two biomes the detail noise decides,
		// which gives ragged borders instead of straight lines along the range limits.
		const auto Blend = Context.Biomes->ResolveBiomeBlend(Height, Moisture);
		const UBiomeTypeData* Biome = (Blend.Secondary && Context.DetailField[Index] < Blend.BlendAlpha) ? Blend.Secondary : Blend.Primary;
		if (!Biome) continue;

		Context.Mutate(Tile,
			FTileMutation()
				.SetBiome(Biome->BiomeType)
				.SetMoisture(TileData::ToPercent(Moisture)),
			Biome == Blend.Primary ? FName(TEXT("Closest biome")) : FName(TEXT("Border blend")));
	}
}


/* Tile types */

void UTileTypePass::Execute(FTileGenerationContext& Context) const
{
	const auto& Layout = Context.GetLayout();
	for (int32 Index = 0; Index < Layout.NumTiles(); ++Index)
	{
		const auto Tile = Layout.ToTile(Index);
		const auto& Data = Context.Grid.GetTile(Tile);
		if (Data.IsWater()) continue;

		const auto* Biome = FindBiome(Context, Data.Biome);
		const UTilesGenerationRuleSet* RuleSet = Biome && Biome->TilesGenerationRuleSet ? Biome->TilesGenerationRuleSet : Context.DefaultRuleSet;

		const auto Noise = STileNoiseContext{ Context.HeightField[Index], Context.MoistureField[Index], Context.DetailField[Index] };
		const auto Type = RuleSet ? RuleSet->ResolveTileType(Noise) : ETileType::Grass;

		Context.Mutate(Tile, FTileMutation().SetType(Type), RuleSet ? FName(TEXT("Biome rules")) : FName(TEXT("No rule set, default")));
	}
}


/* Terraces */

void ULevelConstraintPass::Execute(FTileGenerationContext& Context) const
{
	const auto& Layout = Context.GetLayout();
	const auto Tiles = Context.Grid.GetTiles();

	TArray<uint8> Levels;
	Levels.SetNumUninitialized(Tiles.Num());
	for (int32 Index = 0; Index < Tiles.Num(); ++Index)
	{
		Levels[Index] = Tiles[Index].Height;
	}

	// Water is never left above its banks: where a bank is cut down, the water beside it (and what flows
	// from it) comes down too. The water rules come from the Lakes and Rivers pass; without them every
	// water tile still stays below the land beside it.
	TArray<bool> IsWater;
	IsWater.SetNumUninitialized(Tiles.Num());
	for (int32 Index = 0; Index < Tiles.Num(); ++Index) IsWater[Index] = Tiles[Index].IsWater();
	TileAlgorithms::FWaterLevelRules WaterRules;
	WaterRules.IsWater = IsWater;
	if (Context.WaterBody.Num() == Tiles.Num()) WaterRules.Body = Context.WaterBody;
	WaterRules.NeverAbove = Context.WaterNeverAbove;
	// Regional ledges can be taller than a single ramp. Keep the same bank and flow constraints.
	const auto bRegional = Context.Regions.IsEnabled();
	const uint8 Step = bRegional ? 3 : static_cast<uint8>(MaxStep);
	const auto Clamp = [&]() { return TileAlgorithms::ClampLevelsWithWater(Levels, Layout.Size, Step, WaterRules); };

	Clamp();

	// Merge terraces that are too small, then clamp again: a merge can put a tile two levels from a
	// neighbour, and a clamp can leave a new small piece behind, so repeat until both are settled.
	TArray<bool> IsLand;
	IsLand.SetNumUninitialized(Tiles.Num());
	for (int32 Index = 0; Index < Tiles.Num(); ++Index)
	{
		// Narrow contours on steep rock are the face itself. Merging them erodes the tips
		// and keeps creating new small shelves for all eight rounds.
		IsLand[Index] = Tiles[Index].IsGenerated() && !Tiles[Index].IsWater()
			&& (!bRegional || Levels[Index] <= RegionRules::TreeLine);
	}

	TArray<bool> Merged;
	Merged.Init(false, Tiles.Num());
	TArray<uint8> BeforeMerge;
	constexpr int32 MaxRounds = 8;
	for (int32 Round = 0; Round < MaxRounds && MinTerraceSize > 1; ++Round)
	{
		BeforeMerge = Levels;
		const int32 MergedTiles = TileAlgorithms::MergeSmallAreas(Levels, IsLand, Layout.Size, MinTerraceSize);
		for (int32 Index = 0; Index < Levels.Num(); ++Index)
		{
			if (Levels[Index] != BeforeMerge[Index]) Merged[Index] = true;
		}
		const int32 ClampedTiles = Clamp();
		if (MergedTiles == 0 && ClampedTiles == 0) break;
	}

	for (int32 Index = 0; Index < Levels.Num(); ++Index)
	{
		if (Levels[Index] == Tiles[Index].Height) continue;
		const auto* Reason = Merged[Index] ? TEXT("Too small for a terrace")
			: Context.Regions.IsEnabled() ? TEXT("Regional bank or ledge") : TEXT("Steeper than one level");
		Context.Mutate(Layout.ToTile(Index), FTileMutation().SetHeight(Levels[Index]), Reason);
	}
}


/* Shores */

void UShorePass::Execute(FTileGenerationContext& Context) const
{
	const auto& Layout = Context.GetLayout();

	// Collect first, change after: otherwise a new shore tile could influence its neighbours' decision.
	TArray<TPair<FIntPoint, ETileType>> Changes;
	for (int32 Index = 0; Index < Layout.NumTiles(); ++Index)
	{
		const auto Tile = Layout.ToTile(Index);
		const auto& Data = Context.Grid.GetTile(Tile);
		if (Data.IsWater() || !Context.Grid.HasNeighborOfType(Tile, ETileType::Water)) continue;

		const auto* Biome = FindBiome(Context, Data.Biome);
		if (!Biome || Biome->ShoreTile == ETileType::Water || Biome->ShoreTile == ETileType::ETileType_MAX) continue;

		Changes.Emplace(Tile, Biome->ShoreTile);
	}

	for (const auto& [Tile, Type] : Changes)
	{
		Context.Mutate(Tile, FTileMutation().SetType(Type), TEXT("Next to water"));
	}
}


/* Smoothing */

void UTileSmoothingPass::Execute(FTileGenerationContext& Context) const
{
	const auto& Layout = Context.GetLayout();
	constexpr auto NumTypes = static_cast<int32>(ETileType::ETileType_MAX);

	TArray<TPair<FIntPoint, ETileType>> Changes;
	for (int32 Index = 0; Index < Layout.NumTiles(); ++Index)
	{
		const auto Tile = Layout.ToTile(Index);
		const auto& Data = Context.Grid.GetTile(Tile);

		// Water and shores keep their shape: they are handled by their own passes.
		if (Data.IsWater() || Context.Grid.HasNeighborOfType(Tile, ETileType::Water)) continue;

		int32 SameNeighbors = 0;
		int32 TotalNeighbors = 0;
		int32 TypeCounts[NumTypes] = {};

		for (const auto& Offset : FTileGrid::GetCardinalOffsets())
		{
			const auto* Neighbor = Context.Grid.FindTile(Tile + Offset);
			if (!Neighbor || !Neighbor->IsGenerated()) continue;

			++TotalNeighbors;
			if (Neighbor->Type == Data.Type)
			{
				++SameNeighbors;
			}
			else
			{
				++TypeCounts[static_cast<int32>(Neighbor->Type)];
			}
		}

		if (TotalNeighbors <= 1 || SameNeighbors > 1) continue;

		auto Replacement = ETileType::ETileType_MAX;

		// The biome's override is a preference, not a command: it only wins when a neighbour already has
		// that type. Otherwise a lone tile would become a lone tile of another type, which is still an island.
		const auto* Biome = FindBiome(Context, Data.Biome);
		const auto* Override = Biome ? Biome->SmoothingOverrides.Find(Data.Type) : nullptr;
		if (Override && *Override < ETileType::ETileType_MAX && TypeCounts[static_cast<int32>(*Override)] > 0)
		{
			Replacement = *Override;
		}
		else
		{
			int32 BestCount = 0;
			for (int32 TypeIndex = 0; TypeIndex < NumTypes; ++TypeIndex)
			{
				if (TypeCounts[TypeIndex] <= BestCount) continue;

				BestCount = TypeCounts[TypeIndex];
				Replacement = static_cast<ETileType>(TypeIndex);
			}
		}

		if (Replacement == ETileType::ETileType_MAX || Replacement == ETileType::Water || Replacement == Data.Type)
		{
			continue;
		}
		Changes.Emplace(Tile, Replacement);
	}

	for (const auto& [Tile, Type] : Changes)
	{
		Context.Mutate(Tile, FTileMutation().SetType(Type), TEXT("Isolated tile"));
	}
}


/* Fertility */

FString UFertilityPass::GetSetupError(const FTileGenerationContext& Context) const
{
	if (!Context.Biomes)
	{
		return TEXT("No biome data set is assigned, so there is no soil fertility table");
	}
	return FString();
}

void UFertilityPass::Execute(FTileGenerationContext& Context) const
{
	if (!Context.Biomes) return;

	const auto& Layout = Context.GetLayout();
	for (int32 Index = 0; Index < Layout.NumTiles(); ++Index)
	{
		const auto Tile = Layout.ToTile(Index);
		const auto& Data = Context.Grid.GetTile(Tile);
		if (!Data.IsGenerated()) continue;

		const auto* Biome = FindBiome(Context, Data.Biome);
		const auto BaseFertility = Biome ? static_cast<float>(Biome->BaseFertility) : 0.f;
		const auto Soil = Context.Biomes->GetSoilFertility(Data.Type);

		// The stored moisture, not the noise field, so the same formula works later for runtime changes.
		const auto MoistureFactor = FMath::Lerp(DryFactor, WetFactor, Data.Moisture / 100.f);

		const auto Fertility = BaseFertility * Soil * MoistureFactor;
		Context.Mutate(Tile, FTileMutation().SetFertility(TileData::ToPercent(Fertility / 100.f)),
			Soil > 0.f ? FName(TEXT("Biome, soil and moisture")) : FName(TEXT("Nothing grows on this surface")));
	}
}


/* Slopes */

void USlopePass::Execute(FTileGenerationContext& Context) const
{
	// Keep the ledges flat until Ramps chooses its landings.
	if (Context.Regions.IsEnabled()) return;

	const auto& Grid = Context.Grid;
	const auto& Layout = Context.GetLayout();

	auto Stream = Context.MakeStream(0x51097E5Au);
	const auto NoiseOffset = FVector2D(Stream.FRandRange(0.f, SeedOffsetRange), Stream.FRandRange(0.f, SeedOffsetRange));

	// Corners are numbered like tiles: corner (X, Y) is the north-west corner of tile (X, Y).
	const auto IsSoft = [this, &NoiseOffset](const FIntPoint& InCorner)
	{
		return Perlin01(FVector2D(InCorner.X * NoiseScale + NoiseOffset.X, InCorner.Y * NoiseScale + NoiseOffset.Y)) < SlopeAmount;
	};

	// Every tile is decided from the grid as it was before the pass: only Slope changes, and no
	// decision reads it, so the order does not matter.
	TArray<TPair<FIntPoint, uint8>> Slopes;
	for (int32 Index = 0; Index < Layout.NumTiles(); ++Index)
	{
		const auto Tile = Layout.ToTile(Index);
		const auto& Data = Grid.GetTile(Tile);
		if (!CanChangeShape(Data) || Data.IsSlope()) continue;

		uint8 Mask = 0;
		for (const auto Corner : TileData::AllCorners)
		{
			// The three other tiles that share this corner.
			const auto Toward = TileData::GetCornerOffset(Corner);
			const FIntPoint Around[] = { Tile + FIntPoint(Toward.X, 0), Tile + FIntPoint(0, Toward.Y), Tile + Toward };

			auto bNextToHigher = false;
			for (const auto& Other : Around)
			{
				const auto* OtherData = Grid.FindTile(Other);
				bNextToHigher |= OtherData && TileReachability::IsWalkable(*OtherData) && OtherData->Height == Data.Height + 1;
			}
			if (!bNextToHigher) continue;

			const auto CornerPoint = FIntPoint(Tile.X + (Toward.X > 0 ? 1 : 0), Tile.Y + (Toward.Y > 0 ? 1 : 0));
			if (IsSoft(CornerPoint)) Mask |= static_cast<uint8>(Corner);
		}

		const auto Shape = TileData::GetSlopeShape(Mask);
		if (Shape == ETileSlopeShape::Flat || Shape == ETileSlopeShape::Invalid) continue;
		Slopes.Add({ Tile, Mask });
	}

	for (const auto& [Tile, Mask] : Slopes)
	{
		const auto Shape = TileData::GetSlopeShape(Mask);
		const auto* Reason = Shape == ETileSlopeShape::Edge ? TEXT("Slopes up to the higher ground")
			: Shape == ETileSlopeShape::OuterCorner ? TEXT("Rounds the outside of a hill's corner")
			: TEXT("Fills the inside of a hill's corner");
		Context.Mutate(Tile, FTileMutation().SetSlope(Mask), Reason);
	}
}


/* Ramps */

namespace RegionalRamps
{
	struct FEdge
	{
		FIntPoint Foot;
		FIntPoint Up;
	};

	// Work backwards from the last ramp. On broad shelves turn along the face on a flat
	// landing, then back on the next one. On narrow shelves try a straight flight instead.
	bool TryFlight(FTileGenerationContext& Context, const FEdge& Edge, int32 Rise, int32 Turn,
		TArray<bool>& Reserved)
	{
		const auto& Grid = Context.Grid;
		const auto Side = FIntPoint(-Edge.Up.Y, Edge.Up.X) * Turn;
		const int32 Base = Grid.GetTile(Edge.Foot).Height;
		const auto Clear = [&](const FIntPoint& Tile)
		{
			const auto* Data = Grid.FindTile(Tile);
			return Data && CanChangeShape(*Data) && Data->Height == Base && !Reserved[Context.ToIndex(Tile)];
		};

		// Leave room to walk past the landing. A bend across the neck of a shelf
		// can disconnect the very area it was meant to serve.
		if (Rise > 1 && Turn)
		{
			for (int32 Back = 1; Back <= Rise; ++Back)
			{
				const auto Row = Edge.Foot - Edge.Up * Back;
				for (int32 Across = -2; Across <= 1; ++Across) if (!Clear(Row + Side * Across)) return false;
			}
		}

		struct FStep
		{
			FIntPoint Tile;
			FIntPoint Direction;
			int32 Level;
		};
		TArray<FStep, TInlineAllocator<6>> Steps;
		auto Tile = Edge.Foot;
		auto Direction = Edge.Up;
		for (int32 Level = Rise - 1; Level >= 0; --Level)
		{
			if (!Clear(Tile)) return false;
			Steps.Add({ Tile, Direction, Base + Level });
			Tile -= Direction;
			if (!Level || !Turn) continue;
			if (!Clear(Tile)) return false;
			Steps.Add({ Tile, FIntPoint::ZeroValue, Base + Level });
			// Leave room for the bottom approach of a three-level switchback.
			if (Level == 2)
			{
				Tile -= Direction;
				if (!Clear(Tile)) return false;
				Steps.Add({ Tile, FIntPoint::ZeroValue, Base + Level });
			}
			Direction = Direction == Edge.Up ? Side : FIntPoint::ZeroValue - Edge.Up;
			Tile -= Direction;
		}
		if (!Clear(Tile)) return false;

		Reserved[Context.ToIndex(Tile)] = true;
		Reserved[Context.ToIndex(Edge.Foot + Edge.Up)] = true;
		for (const auto& Step : Steps)
		{
			Reserved[Context.ToIndex(Step.Tile)] = true;
			const uint8 Mask = Step.Direction == FIntPoint::ZeroValue ? 0 : TileData::MakeEdgeSlope(Step.Direction);
			Context.Mutate(Step.Tile, FTileMutation().SetHeight(static_cast<uint8>(Step.Level)).SetSlope(Mask),
				TEXT("Climb a ledge"));
		}
		return true;
	}

	// A thin shelf may have no room even for a straight flight, or a cut may leave a sliver
	// behind a landing. Extend the nearest reachable surface into those pockets, never over water.
	void JoinPockets(FTileGenerationContext& Context)
	{
		const auto& Grid = Context.Grid;
		const auto& Layout = Context.GetLayout();
		TArray<int32> Areas;
		const int32 Count = TileReachability::ComputeWalkRegions(Grid, Areas);
		if (Count <= 1) return;

		TArray<int32> Sizes;
		Sizes.Init(0, Count);
		for (const int32 Area : Areas) if (Area != INDEX_NONE) ++Sizes[Area];
		int32 Main = 0;
		for (int32 Area = 1; Area < Count; ++Area) if (Sizes[Area] > Sizes[Main]) Main = Area;

		// Prefer a way around a crag to cutting straight into it. Always extend across
		// the smallest remaining rise first, so a deep valley cannot gouge long slots
		// into a face which is already accessible from its other side.
		struct FApproach
		{
			int32 Index;
			int32 Entry;
			FIntPoint Offset;
		};
		TArray<FApproach> Pending[256];
		int32 Cost = 256;
		const auto Offer = [&](const FIntPoint& Tile, const FIntPoint& Offset)
		{
			const auto Next = Tile + Offset;
			if (!Layout.Contains(Next)) return;
			const int32 Index = Layout.ToIndex(Next);
			if (Areas[Index] == INDEX_NONE || Areas[Index] == Main) return;

			ETileCorner First, Second;
			TileData::GetEdgeCorners(Offset, First, Second);
			const auto& From = Grid.GetTile(Tile);
			const int32 Target = Grid.GetTile(Next).Height;
			const int32 A = TileData::GetCornerLevel(From, First);
			const int32 B = TileData::GetCornerLevel(From, Second);
			const int32 Entry = FMath::Clamp(Target, FMath::Min(A, B), FMath::Max(A, B));
			const int32 Rise = FMath::Abs(Target - Entry);
			Pending[Rise].Add({ Index, Entry, Offset });
			Cost = FMath::Min(Cost, Rise);
		};
		for (int32 Index = 0; Index < Areas.Num(); ++Index)
		{
			if (Areas[Index] == INDEX_NONE || Areas[Index] == Main) continue;
			const auto Tile = Layout.ToTile(Index);
			for (const auto& Offset : FTileGrid::GetCardinalOffsets())
			{
				if (!Layout.Contains(Tile + Offset)) continue;
				const int32 Next = Layout.ToIndex(Tile + Offset);
				if (Areas[Next] == Main) Offer(Tile + Offset, FIntPoint::ZeroValue - Offset);
			}
		}

		while (Cost < UE_ARRAY_COUNT(Pending))
		{
			if (Pending[Cost].IsEmpty())
			{
				++Cost;
				continue;
			}
			const auto [Index, Entry, Offset] = Pending[Cost].Pop(EAllowShrinking::No);
			if (Areas[Index] == Main) continue;
			const auto Tile = Layout.ToTile(Index);
			const int32 Exit = FMath::Clamp<int32>(Grid.GetTile(Tile).Height, Entry - 1, Entry + 1);
			const uint8 Level = static_cast<uint8>(FMath::Min(Entry, Exit));
			const uint8 Mask = Entry == Exit ? 0
				: TileData::MakeEdgeSlope(Exit > Entry ? Offset : FIntPoint::ZeroValue - Offset);
			Context.Mutate(Tile, FTileMutation().SetHeight(Level).SetSlope(Mask), TEXT("Join a narrow ledge"));
			Areas[Index] = Main;
			for (const auto& Direction : FTileGrid::GetCardinalOffsets()) Offer(Tile, Direction);
		}
	}

	void Connect(FTileGenerationContext& Context)
	{
		const auto& Grid = Context.Grid;
		const auto& Layout = Context.GetLayout();
		TArray<int32> Areas;
		const int32 Count = TileFarmSites::ComputeFlatAreas(Grid, Areas);
		if (Count <= 1) return;

		// Join flat areas in seed order. Union by size avoids flooding the whole map again
		// for every new ramp. Check actual corner connections once after all the cuts.
		TArray<int32> Parents;
		Parents.Init(-1, Count);
		const auto Root = [&Parents](int32 Area)
		{
			while (Parents[Area] >= 0) Area = Parents[Area];
			return Area;
		};
		TArray<FEdge> Edges;
		for (int32 Index = 0; Index < Areas.Num(); ++Index)
		{
			if (Areas[Index] == INDEX_NONE) continue;
			const auto Tile = Layout.ToTile(Index);
			for (const auto& Offset : FTileGrid::GetCardinalOffsets())
			{
				const auto Next = Tile + Offset;
				if (!Layout.Contains(Next) || Areas[Layout.ToIndex(Next)] == INDEX_NONE) continue;
				if (Grid.GetTile(Next).Height > Grid.GetTiles()[Index].Height) Edges.Add({ Tile, Offset });
			}
		}

		auto Stream = Context.MakeStream(0x4A3B9001u);
		TArray<bool> Reserved;
		Reserved.Init(false, Areas.Num());
		for (int32 I = Edges.Num() - 1; I >= 0; --I)
		{
			Edges.Swap(I, Stream.RandRange(0, I));
			const auto& Edge = Edges[I];
			const auto Top = Edge.Foot + Edge.Up;
			const int32 Low = Layout.ToIndex(Edge.Foot);
			const int32 High = Layout.ToIndex(Top);
			if (Reserved[High] || Reserved[Low]) continue;
			int32 A = Root(Areas[Low]);
			int32 B = Root(Areas[High]);
			if (A == B) continue;

			const int32 Rise = Grid.GetTile(Top).Height - Grid.GetTile(Edge.Foot).Height;
			const int32 Turn = Stream.RandRange(0, 1) ? 1 : -1;
			const auto bTurned = Rise > 1 && (TryFlight(Context, Edge, Rise, Turn, Reserved)
				|| TryFlight(Context, Edge, Rise, -Turn, Reserved));
			if (!bTurned && !TryFlight(Context, Edge, Rise, 0, Reserved)) continue;
			if (Parents[A] > Parents[B]) Swap(A, B);
			Parents[A] += Parents[B];
			Parents[B] = A;
		}
		JoinPockets(Context);
	}
}

void URampPass::Execute(FTileGenerationContext& Context) const
{
	if (Context.Regions.IsEnabled())
	{
		RegionalRamps::Connect(Context);
		// Set the bare surface after the last change of height, before roads and resources.
		const auto Tiles = Context.Grid.GetTiles();
		for (int32 Index = 0; Index < Tiles.Num(); ++Index)
		{
			if (Tiles[Index].Height <= RegionRules::TreeLine || Tiles[Index].IsWater()) continue;
			Context.Mutate(Context.GetLayout().ToTile(Index), FTileMutation().SetType(ETileType::Rock)
				.SetBiome(Context.Regions.Mountains.Upland).SetFertility(0), TEXT("Above the tree line"));
		}
		return;
	}

	const auto& Grid = Context.Grid;
	const auto& Layout = Context.GetLayout();

	TArray<int32> Regions;
	const int32 NumRegions = TileReachability::ComputeWalkRegions(Grid, Regions);
	if (NumRegions <= 1) return;

	// Every island starts from its largest area (the lowest index wins a tie, so it is deterministic).
	// Ramps never cross water, so an island that is not given a start of its own would never be joined.
	TArray<int32> Islands;
	const int32 NumIslands = TileReachability::ComputeLandIslands(Grid, Islands);

	TArray<int32> RegionSizes;
	RegionSizes.Init(0, NumRegions);
	TArray<int32> RegionIsland;
	RegionIsland.Init(INDEX_NONE, NumRegions);
	for (int32 Index = 0; Index < Regions.Num(); ++Index)
	{
		if (Regions[Index] == INDEX_NONE) continue;
		++RegionSizes[Regions[Index]];
		RegionIsland[Regions[Index]] = Islands[Index];
	}

	TArray<int32> IslandStart;
	IslandStart.Init(INDEX_NONE, NumIslands);
	for (int32 Region = 0; Region < NumRegions; ++Region)
	{
		int32& Start = IslandStart[RegionIsland[Region]];
		if (Start == INDEX_NONE || RegionSizes[Region] > RegionSizes[Start]) Start = Region;
	}

	// Every place a ramp could join two different areas: a flat land tile with higher ground in front
	// of it, whose edge is one level up, and ground behind it on the tile's own level, so the ramp
	// can be walked onto.
	struct FCandidate
	{
		FIntPoint Tile;
		FIntPoint Offset;
		int32 LowRegion;
		int32 HighRegion;
	};
	const auto CanPlace = [&Grid](const FIntPoint& InTile, const FIntPoint& InOffset)
	{
		const auto& Data = Grid.GetTile(InTile);
		const auto* High = Grid.FindTile(InTile + InOffset);
		const auto* Back = Grid.FindTile(InTile - InOffset);
		return CanChangeShape(Data) && !Data.IsSlope()
			&& High && TileReachability::IsWalkable(*High) && IsEdgeAtLevel(*High, FIntPoint::ZeroValue - InOffset, Data.Height + 1)
			&& Back && TileReachability::IsWalkable(*Back) && IsEdgeAtLevel(*Back, InOffset, Data.Height);
	};

	TArray<FCandidate> Candidates;
	for (int32 Index = 0; Index < Layout.NumTiles(); ++Index)
	{
		const auto Tile = Layout.ToTile(Index);
		if (Regions[Index] == INDEX_NONE) continue;

		for (const auto& Offset : FTileGrid::GetCardinalOffsets())
		{
			if (!CanPlace(Tile, Offset)) continue;

			const int32 HighRegion = Regions[Layout.ToIndex(Tile + Offset)];
			if (HighRegion == Regions[Index]) continue;
			Candidates.Add({ Tile, Offset, Regions[Index], HighRegion });
		}
	}

	TArray<bool> Reached;
	Reached.Init(false, NumRegions);
	for (const int32 Start : IslandStart) Reached[Start] = true;

	auto Stream = Context.MakeStream(0x4A3B9001u);
	TArray<int32> Valid;
	while (true)
	{
		Valid.Reset();
		for (int32 Index = 0; Index < Candidates.Num(); ++Index)
		{
			const auto& Candidate = Candidates[Index];
			if (Reached[Candidate.LowRegion] == Reached[Candidate.HighRegion]) continue;
			// An earlier ramp may have used the tile, or the ground in front of or behind it.
			if (!CanPlace(Candidate.Tile, Candidate.Offset)) continue;
			Valid.Add(Index);
		}
		if (Valid.IsEmpty()) break;

		// Any valid place joins one more area; picking from the seed spreads ramps around instead of
		// always using the first edge in grid order.
		const auto& Chosen = Candidates[Valid[Stream.RandRange(0, Valid.Num() - 1)]];
		Context.Mutate(Chosen.Tile, FTileMutation().SetSlope(TileData::MakeEdgeSlope(Chosen.Offset)), TEXT("Joins a terrace to the rest of the land"));

		Reached[Chosen.LowRegion] = true;
		Reached[Chosen.HighRegion] = true;
	}
}
