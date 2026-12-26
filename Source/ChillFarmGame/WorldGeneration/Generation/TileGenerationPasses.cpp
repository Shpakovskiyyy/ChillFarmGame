#include "Generation/TileGenerationPasses.h"

#include "Generation/ParallelTiles.h"
#include "Generation/TileGenerationContext.h"
#include "RegionRules.h"
#include "TileAlgorithms.h"
#include "TileMoisture.h"
#include "TileNoise.h"
#include "TileReachability.h"
#include "TileNoiseContext.h"
#include "BiomeTypeData.h"
#include "BiomeTypeDataSet.h"
#include "TilesGenerationRuleSet.h"

#include "Async/ParallelFor.h"


namespace
{
	float Perlin01(const FVector2D& InPoint)
	{
		return FMath::Clamp(TileNoise::Perlin2D(InPoint) * 0.5f + 0.5f, 0.f, 1.f);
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
	Context.Regions = RegionRules::Generate(Context.GetLayout(), Context.MakeStream(RegionRules::LayoutSalt), Profiles);
}

/* Terrain */

void UTerrainNoisePass::Execute(FTileGenerationContext& Context) const
{
	const auto& Layout = Context.GetLayout();

	// Every offset comes from the seed, including the detail noise (it used to ignore the seed, so
	// biome borders had the same pattern in every world).
	constexpr uint32 TerrainNoiseSalt = 0x5EED7E44u;
	constexpr uint32 MountainReliefSalt = 0x43E57A19u;
	auto Stream = Context.MakeStream(TerrainNoiseSalt);
	const auto RandomOffset = [&Stream, this]()
	{
		return FVector2D(Stream.FRandRange(0.f, SeedOffsetRange), Stream.FRandRange(0.f, SeedOffsetRange));
	};
	const auto NoiseOffset = RandomOffset();
	const auto WarpOffset = RandomOffset();
	const auto MoistureOffset = RandomOffset();
	const auto DetailOffset = RandomOffset();
	Context.WaterLevel = WaterLevel;
	const auto& Map = Context.Regions;
	const auto& Field = Map.Field;
	const auto Size = Field.Size == FIntPoint::ZeroValue ? Layout.Size : Field.Size;
	const auto Relief = RegionRules::FRelief(Field, Context.MakeStream(MountainReliefSalt), ReliefSettings);

	// Rows on several cores: a tile reads only the seed and its own region, and writes only its own fields.
	ParallelFor(TEXT("TerrainNoise"), Size.Y, TileAlgorithms::MinParallelRows, [&](int32 Y)
	{
		for (int32 X = 0; X < Size.X; ++X)
		{
			const auto Tile = Field.Tile(X, Y);
			const int32 Index = Context.ToIndex(Tile);

			const auto PX = X * NoiseScale + NoiseOffset.X;
			const auto PY = Y * NoiseScale + NoiseOffset.Y;

			const auto WarpX = TileNoise::Perlin2D(FVector2D(PX + WarpOffset.X, PY + WarpOffset.Y));
			const auto WarpY = TileNoise::Perlin2D(FVector2D(PX - WarpOffset.Y, PY + WarpOffset.X));
			const auto Warped = FVector2D(PX + WarpX * WarpStrength, PY + WarpY * WarpStrength);

			const auto Height = Perlin01(Warped);
			const auto Moisture = Perlin01(Warped + MoistureOffset);
			const auto Detail = Perlin01(FVector2D(X * DetailNoiseScale + DetailOffset.X,
				Y * DetailNoiseScale + DetailOffset.Y));

			const auto Amount = Map.Blend(Index, &FRegionSettings::ReliefAmount);
			const auto Range = Amount > 0.f ? Amount * Relief.SampleAt(Field, X, Y) : 0.f;
			// A gentle fall across the map, steepening through the foothills. Include
			// the apron of the range even between spurs so its valleys drain outwards.
			const auto Grade = 0.5f - X / static_cast<float>(Size.X) + Amount;
			const auto Tilt = Map.Blend(Index, &FRegionSettings::Tilt) * Grade;
			const auto Grain = Map.Blend(Index, &FRegionSettings::DetailAmount) * (Detail - 0.5f);
			Context.HeightField[Index] = Height + Grain + Tilt + Range;
			const auto Hills = Map.Blend(Index, &FRegionSettings::HillAmount);
			if (Hills > 0.f)
			{
				const auto Point = FVector2D(X, Y) / Map.Blend(Index, &FRegionSettings::HillScale) + NoiseOffset;
				const auto Levels = RegionRules::HillLevels(Point, Map.Blend(Index, &FRegionSettings::HillHeight),
					Map.Blend(Index, &FRegionSettings::ShelfHeight), Height + Grain);
				Context.HeightField[Index] = FMath::Lerp(Context.HeightField[Index],
					WaterLevel + Levels * RegionRules::LandformNoisePerLevel + Tilt, Hills);
			}
			const auto Mesas = Map.MesaWeight(Index);
			if (Mesas > 0.f)
			{
				const auto Levels = RegionRules::MesaLevels(FVector2f(X, Y), Context.Seed,
					Map.Blend(Index, &FRegionSettings::MesaSpacing), Map.Blend(Index, &FRegionSettings::CanyonWidth),
					Map.Blend(Index, &FRegionSettings::MesaHeight), Detail);
				Context.HeightField[Index] = FMath::Lerp(Context.HeightField[Index],
					WaterLevel + Levels * RegionRules::LandformNoisePerLevel, Mesas);
			}
			Context.MoistureField[Index] = Moisture;
			Context.DetailField[Index] = Detail;
		}
	});

	ULakesAndRiversPass::MarkSea(Context);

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
	const auto& Map = Context.Regions;
	ParallelTiles::Mutate(TEXT("Elevation"), Context, [&](int32 Index, FTileMutation& OutMutation)
	{
		if (Context.Grid.GetTiles()[Index].IsWater())
		{
			// The low lakes from the height noise: one level below the ground.
			OutMutation.SetHeight(static_cast<uint8>(FMath::Max(BaseLevel - 1, 0)));
			return TEXT("Water below the ground");
		}

		auto Scale = 1.f;
		auto BiomeCap = static_cast<float>(MaxLevel);
		if (Context.Biomes && Map.At(Index).bUseBiomeSettings)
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

		auto Base = static_cast<float>(BaseLevel);
		int32 Cap = BaseLevel + FMath::Min(MaxLevel, FMath::RoundToInt32(BiomeCap));
		if (!Map.At(Index).bUseBiomeSettings)
		{
			Base = Map.Blend(Index, &FRegionSettings::BaseLevel);
			Scale = Map.Blend(Index, &FRegionSettings::HeightScale);
			// Ease the ceiling down early on the lower side of a blend. Even at a
			// junction a lowland never inherits a cliff from a neighbouring range.
			const auto Average = Map.Blend(Index, &FRegionSettings::MaxLevel);
			auto Ceiling = Average;
			const auto& Pair = Map.Tiles[Index];
			if (Pair.Blend > 0.f)
			{
				for (int32 I = 0; I < Map.Profiles.Num(); ++I)
				{
					const auto Share = FMath::SmoothStep(0.f, FullCapWeight, Pair.Weights[I]);
					const auto Limit = static_cast<float>(Map.Profiles[I].MaxLevel);
					Ceiling = FMath::Min(Ceiling, FMath::Lerp(Average, Limit, Share));
				}
			}
			Cap = FMath::RoundToInt32(Ceiling);
		}
		const auto AboveWater = FMath::Max(Context.HeightField[Index] - Context.WaterLevel, 0.f);
		const auto Steps = AboveWater * Scale / LevelStep;
		const int32 Level = FMath::FloorToInt32(Base) + FMath::FloorToInt32(Steps + FMath::Frac(Base));
		OutMutation.SetHeight(static_cast<uint8>(FMath::Clamp(Level, 0, Cap)));
		return TEXT("Elevation from height noise and biome");
	});
}


/* Lakes and rivers */

void ULakesAndRiversPass::MarkSea(FTileGenerationContext& Context)
{
	for (int32 Index = 0; Index < Context.HeightField.Num(); ++Index)
	{
		if (Context.HeightField[Index] > Context.WaterLevel) continue;
		const auto& Profile = Context.Regions.At(Index);
		if (!Profile.bUseSeaLevel || Profile.RiverAmount <= 0.f) continue;
		Context.Mutate(Context.GetLayout().ToTile(Index),
			FTileMutation().SetType(ETileType::Water).SetBiome(EBiomeType::Water).SetMoisture(100).SetHeight(0),
			TEXT("Below water level"));
	}
}

int32 ULakesAndRiversPass::GetRiverTarget(int32 InNumTiles) const
{
	// Rounded up, so any density gives a small map at least one river.
	constexpr auto TilesPerDensityArea = 128.0 * 128.0;
	return FMath::CeilToInt32(static_cast<double>(RiverDensity) * InNumTiles / TilesPerDensityArea);
}

int32 ULakesAndRiversPass::PickBankDrop(const FTileGenerationContext& Context, int32 InBodyKey) const
{
	// Its own stream per body, so the choice depends on the seed and the body only.
	constexpr uint32 BankDropSalt = 0x5B4A7E01u;
	const uint32 PassSeed = static_cast<uint32>(Context.MakeStream(BankDropSalt).GetInitialSeed());
	const auto Stream = FRandomStream(static_cast<int32>(HashCombineFast(PassSeed, static_cast<uint32>(InBodyKey))));
	return Stream.FRand() < FlushShoreChance ? 0 : 1;
}

namespace
{
	enum class ELakeShape : uint8
	{
		Valley,
		Bent,
		Bays,
		Count
	};

	// Walk the shape cycle in either direction. Only accepted lakes advance it,
	// so rejecting a basin cannot give the next lake the previous one's outline.
	ELakeShape PickLakeShape(uint32 Seed, int32 LakeIndex)
	{
		constexpr uint32 Count = static_cast<uint32>(ELakeShape::Count);
		const uint32 Step = (Seed & 1u) ? Count - 1 : 1;
		return static_cast<ELakeShape>((Seed % Count + Step * LakeIndex) % Count);
	}

	const FIntPoint BankOffsets[] = { { 1, 0 }, { 1, 1 }, { 0, 1 }, { -1, 1 },
		{ -1, 0 }, { -1, -1 }, { 0, -1 }, { 1, -1 } };

	// Expand by complete rings, including the diagonals. Reuse the open water mask
	// for the visited tiles, then leave only the lake marked for channel routing.
	void CollectLakeBanks(FTileGenerationContext& Context, const TArray<int32>& Lake,
		TBitArray<>& OpenLake, int32 Width, int32 Run)
	{
		const auto& Layout = Context.GetLayout();
		auto Front = Lake;
		TArray<int32> Next;
		const int32 First = Context.LakeBanks.Num();
		for (int32 Ring = 0; Ring < Width && !Front.IsEmpty(); ++Ring)
		{
			Next.Reset();
			for (const int32 Index : Front)
			{
				const auto Tile = Layout.ToTile(Index);
				for (const auto& Offset : BankOffsets)
				{
					const auto Point = Tile + Offset;
					if (!Layout.Contains(Point)) continue;
					const int32 I = Layout.ToIndex(Point);
					if (OpenLake[I]) continue;
					OpenLake[I] = true;
					Next.Add(I);
					Context.LakeBanks.Add({ I, Lake[0], Ring / Run });
				}
			}
			Swap(Front, Next);
		}
		for (int32 I = First; I < Context.LakeBanks.Num(); ++I) OpenLake[Context.LakeBanks[I].Index] = false;
	}

	// Adding water is safe when all the remaining land touching that tile can still
	// walk around it. Count runs on the eight-neighbour ring, including the map edge.
	bool CanFlood(const FTileGridLayout& Layout, const TArray<bool>& Wet, int32 Index,
		const FRegionSettings& Profile, const TBitArray<>& OpenLake, bool bAllowLongRuns = false)
	{
		if (Profile.RiverAmount <= 0.f) return false;
		const auto Tile = Layout.ToTile(Index);
		const auto& Ring = BankOffsets;
		if (Profile.bKeepLandConnected)
		{
			int32 Runs = 0;
			auto bPrevious = false;
			auto bFirst = false;
			for (int32 I = 0; I < UE_ARRAY_COUNT(Ring); ++I)
			{
				const auto Next = Tile + Ring[I];
				const auto bLand = Layout.Contains(Next) && !Wet[Layout.ToIndex(Next)];
				if (!I) bFirst = bLand;
				if (bLand && !bPrevious) ++Runs;
				bPrevious = bLand;
			}
			if (bFirst && bPrevious) --Runs;
			if (Runs > 1) return false;
		}

		// Check river paths and ponds up to the shore. A broad lake and the width of a
		// river are exempt: refusing a tile there leaves a dry tooth in open water.
		if (bAllowLongRuns || Profile.MaxStraightRun <= 0) return true;
		constexpr int32 WaterFootprintAxisCount = 4;
		constexpr int32 WaterFootprintDirectionCount = UE_ARRAY_COUNT(Ring);
		for (int32 Axis = 0; Axis < WaterFootprintAxisCount; ++Axis)
		{
			int32 Length = 1;
			for (int32 I = Axis; I < WaterFootprintDirectionCount; I += WaterFootprintAxisCount)
			{
				auto Next = Tile + Ring[I];
				while (Layout.Contains(Next) && Wet[Layout.ToIndex(Next)] && !OpenLake[Layout.ToIndex(Next)])
				{
					if (++Length > Profile.MaxStraightRun) return false;
					Next += Ring[I];
				}
			}
		}
		return true;
	}
}

void ULakesAndRiversPass::Execute(FTileGenerationContext& Context) const
{
	const auto& Grid = Context.Grid;
	const auto& Layout = Context.GetLayout();
	const int32 NumTiles = Layout.NumTiles();
	if (NumTiles == 0 || Context.HeightField.Num() != NumTiles) return;

	const auto& Map = Context.Regions;

	TArray<double> Catchment;
	Catchment.Init(0.0, Map.Profiles.Num());
	for (int32 Index = 0; Index < NumTiles; ++Index)
	{
		if (Map.At(Index).RiverAmount <= 0.f) continue;
		Catchment[static_cast<int32>(Map.Primary(Index))] += Map.Blend(Index, &FRegionSettings::RiverAmount);
	}

	// Priority flood: from the map edge and the existing water inwards, lowest first. Filled[i] is the
	// lowest height at which water on tile i could run off; Downstream[i] is where it runs to (none for
	// the starting tiles). A tiny rise per step keeps water running across flat filled ground.
	constexpr int32 NewRunLengthTiles = 2;
	constexpr auto FlatRise = 1e-5f;
	TArray<float> Filled;
	Filled.Init(MAX_flt, NumTiles);
	TArray<int32> Downstream;
	Downstream.Init(INDEX_NONE, NumTiles);
	TArray<int32> Run;
	Run.Init(1, NumTiles);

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
		if (Map.At(Index).RiverAmount <= 0.f) continue;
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
			if (Done[NextIndex] || Map.At(NextIndex).RiverAmount <= 0.f) continue;

			// A little grade variation breaks ties across filled flats, where a constant
			// cost would otherwise favour long runs along the grid axes.
			const auto Grain = Map.Blend(NextIndex, &FRegionSettings::DetailAmount);
			const auto Straight = Downstream[Node.Index] != INDEX_NONE
				&& Downstream[Node.Index] == Node.Index - (NextIndex - Node.Index);
			const auto Texture = Context.DetailField[NextIndex] * FlatRoughness;
			const int32 Limit = Map.At(NextIndex).MaxStraightRun;
			const auto Bend = Straight && Limit > 0 && Run[Node.Index] >= Limit / 2;
			const auto Cost = Bend ? FlatRoughness * Limit : Straight ? StraightCost : 0.f;
			const auto Rise = FlatRise * (1.f + Grain * (Texture + Cost));
			const auto Height = FMath::Max(Context.HeightField[NextIndex], Filled[Node.Index] + Rise);
			if (Height >= Filled[NextIndex]) continue;
			Filled[NextIndex] = Height;
			Downstream[NextIndex] = Node.Index;
			Run[NextIndex] = Straight ? Run[Node.Index] + 1 : NewRunLengthTiles;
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
	Context.LakeBanks.Reset();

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

	auto Wet = IsWater;
	const auto IsBasin = [&](int32 Index)
	{
		if (Filled[Index] == MAX_flt || IsWater[Index]) return false;
		const auto Depth = Filled[Index] - Context.HeightField[Index];
		return Depth * Map.Blend(Index, &FRegionSettings::RiverAmount) >= MinLakeDepth;
	};

	// Lakes: groups of tiles the flood filled deep enough.
	struct FBasin
	{
		TArray<int32> Tiles;
		float Priority;
		bool bLarge;
	};
	TArray<FBasin> Basins;
	constexpr uint32 BasinRankingSalt = 0x11BB0D41u;
	constexpr double BasinNoiseOffsetRange = 256.0;
	auto BasinStream = Context.MakeStream(BasinRankingSalt);
	const auto BasinOffset = FVector2D(BasinStream.FRand(), BasinStream.FRand()) * BasinNoiseOffsetRange;
	TArray<bool> Visited;
	Visited.Init(false, NumTiles);
	for (int32 Start = 0; Start < NumTiles; ++Start)
	{
		if (Visited[Start] || !IsBasin(Start)) continue;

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
				if (Visited[NextIndex] || !IsBasin(NextIndex)) continue;
				Visited[NextIndex] = true;
				Group.Add(NextIndex);
			}
		}
		if (Group.Num() < MinLakeSize) continue;
		// Rank nearby ponds together, with a random component for isolated pools.
		const auto& Profile = Map.At(Start);
		const auto bLarge = Profile.LargeLakeDensity > 0.f && Group.Num() >= MinLargeLakeSize;
		const auto Limit = Map.Blend(Start, &FRegionSettings::MaxLakeSize);
		if (!bLarge && Limit > 0.f && Group.Num() > FMath::RoundToInt32(Limit)) continue;
		auto Priority = bLarge ? static_cast<float>(Group.Num()) : -static_cast<float>(Start);
		if (!bLarge && Profile.PondDensity > 0.f)
		{
			const auto Point = FVector2D(Layout.ToTile(Start)) / Profile.PondClusterScale;
			Priority = BasinStream.FRand() + Profile.PondClusterWeight * TileNoise::Perlin2D(Point + BasinOffset);
		}
		Basins.Add({ MoveTemp(Group), Priority, bLarge });
	}

	Basins.Sort([](const FBasin& A, const FBasin& B)
	{
		if (A.Priority != B.Priority) return A.Priority > B.Priority;
		return A.Tiles[0] < B.Tiles[0];
	});
	constexpr double TilesPerMillion = 1.e6;
	TArray<int32> LakesLeft, PondsLeft, Shores;
	auto bValleyReserved = false;
	for (int32 I = 0; I < Catchment.Num(); ++I)
	{
		LakesLeft.Add(FMath::RoundToInt32(Catchment[I] * Map.Profiles[I].LargeLakeDensity / TilesPerMillion));
		bValleyReserved |= LakesLeft.Last() > 0 && Map.Profiles[I].HillAmount > 0.5f;
		const auto Density = Map.Profiles[I].PondDensity;
		PondsLeft.Add(Density > 0.f ? FMath::RoundToInt32(Catchment[I] * Density / TilesPerMillion) : MAX_int32);
	}
	TSet<int32> LargeLakes;
	TBitArray<> OpenLake(false, NumTiles);
	for (auto& Basin : Basins)
	{
		Group = MoveTemp(Basin.Tiles);
		int32 Start = Group[0];
		const int32 Region = static_cast<int32>(Map.Primary(Start));
		int32& Needed = Basin.bLarge ? LakesLeft[Region] : PondsLeft[Region];
		if (!Needed) continue;
		if (Basin.bLarge)
		{
			// Anchor a broad hollow in the basin, near its centre and below its spill level.
			// The long axis follows the basin. Warp in map space so opposite shores
			// can develop different coves without projecting noise out along rays.
			auto Centre = FVector2D::ZeroVector;
			for (const int32 Index : Group) Centre += FVector2D(Layout.ToTile(Index));
			Centre /= Group.Num();
			auto Best = MAX_dbl;
			auto Axis = FVector2D::ZeroVector;
			for (const int32 Index : Group)
			{
				const auto Delta = FVector2D(Layout.ToTile(Index)) - Centre;
				Axis += FVector2D(Delta.X * Delta.X - Delta.Y * Delta.Y, 2.0 * Delta.X * Delta.Y);
				if (Map.Primary(Index) != Map.Primary(Start) || Delta.SizeSquared() >= Best) continue;
				Best = Delta.SizeSquared();
				Start = Index;
			}
			const auto Angle = 0.5 * FMath::Atan2(Axis.Y, Axis.X);
			const auto Along = FVector2D(FMath::Cos(Angle), FMath::Sin(Angle));
			const auto Radius = FMath::Clamp(FMath::Sqrt(Group.Num() / UE_PI), MinLakeRadius, MaxLakeRadius);
			const auto Origin = Layout.ToTile(Start);
			// Follow the long axis of a hill valley. Leave the rounder lake
			// shapes to open ground when both kinds of basin are available.
			auto Kind = PickLakeShape(Context.Seed, LargeLakes.Num());
			const auto Hills = Map.Blend(Start, &FRegionSettings::HillAmount);
			if (Hills > 0.5f)
			{
				Kind = ELakeShape::Valley;
			}
			else if (bValleyReserved && Kind == ELakeShape::Valley)
			{
				Kind = PickLakeShape(Context.Seed, LargeLakes.Num() + 1);
			}
			constexpr uint32 LakeShapeSalt = 0x3764B513u;
			auto Shape = Context.MakeStream(LakeShapeSalt ^ static_cast<uint32>(Start));
			const auto Phase = Shape.FRandRange(-UE_PI, UE_PI);
			const auto Bias = Shape.FRandRange(-LakeAsymmetry, LakeAsymmetry);
			const auto Shore = BasinOffset + FVector2D(Origin) * (ShoreFrequency / Radius);
			const auto bValley = Kind == ELakeShape::Valley;
			const auto Stretch = bValley ? ValleyLakeStretch : LakeStretch;
			const auto Bends = bValley ? ValleyLakeBends : 1.f;
			// Stretch narrows the lake to keep its area. Ease that compression
			// on the centre line so inlets can still turn around a hillside.
			const auto Swing = LakeBend * FMath::Lerp(1.f, FMath::Sqrt(Stretch), Hills);
			const auto Waist = bValley ? 0.f : LakeWaist;
			const auto InsideShore = [&](FVector2D P)
			{
				const auto Sample = Shore + P * ShoreFrequency;
				P.X += ShoreRoughness * TileNoise::Perlin2D(Sample);
				P.Y += ShoreRoughness * TileNoise::Perlin2D(Sample + BasinOffset);
				const auto U = FVector2D::DotProduct(P, Along);
				const auto V = FVector2D::CrossProduct(P, Along);
				if (Kind == ELakeShape::Bays)
				{
					// Vary the spacing along the shore as well as the reach of each bay.
					// Normalise by the mean squared radius before the angular shift.
					const auto Theta = FMath::Atan2(V, U);
					const auto Bearing = Theta + LakeBaySkew * FMath::Cos(Theta);
					const auto Reach = 1.0 + LakeBayDepth * FMath::Cos(LakeBayCount * Bearing + Phase)
						+ Bias * FMath::Cos(2.0 * Theta);
					const auto MeanSquare = 1.0 + 0.5 * (FMath::Square(LakeBayDepth) + FMath::Square(Bias));
					return P.SizeSquared() * MeanSquare <= FMath::Square(Reach);
				}

				// Bend the inlet and redistribute width without changing the target area.
				// Over a unit disc the mean of X squared is 1/4 and the odd sine averages to zero.
				const auto X = U / Stretch;
				if (FMath::Abs(X) > 1.0) return false;
				const auto Bend = Swing * FMath::Cos(UE_DOUBLE_PI * Bends * X + Phase);
				const auto Width = 1.0 + Waist * (4.0 * X * X - 1.0)
					+ Bias * FMath::Sin(2.0 * UE_DOUBLE_PI * X);
				return X * X + FMath::Square((V * Stretch - Bend) / Width) <= 1.0;
			};
			Group.Reset();
			Group.Add(Start);
			OpenLake[Start] = true;
			auto bClipped = false;
			for (int32 Head = 0; Head < Group.Num(); ++Head)
			{
				const auto Tile = Layout.ToTile(Group[Head]);
				for (const auto& Step : FTileGrid::GetCardinalOffsets())
				{
					const auto Next = Tile + Step;
					if (!Layout.Contains(Next))
					{
						bClipped |= InsideShore(FVector2D(Next - Origin) / Radius);
						continue;
					}
					const int32 Index = Layout.ToIndex(Next);
					if (OpenLake[Index]) continue;
					if (!InsideShore(FVector2D(Next - Origin) / Radius)) continue;
					if (Wet[Index] || Map.Primary(Index) != Map.Primary(Start))
					{
						bClipped = true;
						continue;
					}
					Group.Add(Index);
					OpenLake[Index] = true;
				}
			}
			for (const int32 Index : Group) OpenLake[Index] = false;
			// A long inlet cut off by a divide leaves a straight wall across
			// the lake. Try the next basin before committing any water.
			if (bClipped && Hills > 0.f) continue;
		}
		const int32 Spacing = Map.At(Start).PondSpacing;
		if (Spacing > 0 && Shores.ContainsByPredicate([&](int32 Other)
		{
			const auto Distance = Layout.ToTile(Other) - Layout.ToTile(Start);
			return Distance.SizeSquared() < FMath::Square(Spacing);
		})) continue;

		// Grow from the first wet tile in flood order. A rejected neck leaves
		// the far shore dry, so every retained part of the lake is connected.
		int32 Kept = 0;
		for (const int32 Index : Group)
		{
			if (Wet[Index] || !CanFlood(Layout, Wet, Index, Map.At(Index), OpenLake, Basin.bLarge)) continue;
			if (Index != Start)
			{
				const auto Tile = Layout.ToTile(Index);
				auto bTouches = false;
				for (const auto& Offset : FTileGrid::GetCardinalOffsets())
				{
					const auto Next = Tile + Offset;
					if (Layout.Contains(Next) && Body[Layout.ToIndex(Next)] == Start) bTouches = true;
				}
				if (!bTouches) continue;
			}
			Group[Kept++] = Index;
			Wet[Index] = true;
			Body[Index] = Start;
		}
		Group.SetNum(Kept, EAllowShrinking::No);
		if (Basin.bLarge)
		{
			// A rounded end can still rasterise to a single projecting tile. Peel
			// those tips back towards the anchor, keeping every through connection.
			for (int32 I = Kept - 1; I > 0; --I)
			{
				const int32 Index = Group[I];
				const auto Tile = Layout.ToTile(Index);
				int32 Neighbours = 0;
				for (const auto& Step : FTileGrid::GetCardinalOffsets())
				{
					const auto Next = Tile + Step;
					if (Layout.Contains(Next) && Body[Layout.ToIndex(Next)] == Start) ++Neighbours;
				}
				if (Neighbours > 1) continue;
				Wet[Index] = false;
				Body[Index] = INDEX_NONE;
				Group.RemoveAt(I, 1, EAllowShrinking::No);
			}
		}
		const int32 Minimum = Basin.bLarge ? MinLargeLakeSize : MinLakeSize;
		if (Group.Num() < Minimum || (Basin.bLarge && Group.Num() > MaxLargeLakeSize))
		{
			for (const int32 Index : Group)
			{
				Wet[Index] = false;
				Body[Index] = INDEX_NONE;
			}
			continue;
		}

		--Needed;
		if (Basin.bLarge)
		{
			LargeLakes.Add(Start);
			for (const int32 Index : Group) OpenLake[Index] = true;
			CollectLakeBanks(Context, Group, OpenLake, LakeBankWidth, FMath::Max(1, LakeBankRun));
		}
		if (Spacing > 0) Shores.Add(Start);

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
	constexpr uint32 RiverSourceOrderSalt = 0x21FE4A11u;
	auto Stream = Context.MakeStream(RiverSourceOrderSalt);
	TArray<int32> Candidates;
	for (int32 Index = 0; Index < NumTiles; ++Index)
	{
		const auto Tile = Layout.ToTile(Index);
		const auto bEdge = Tile.X == 0 || Tile.Y == 0 || Tile.X == Layout.Size.X - 1 || Tile.Y == Layout.Size.Y - 1;
		if (bEdge || IsWater[Index] || Filled[Index] == MAX_flt) continue;
		if (Context.HeightField[Index] >= SourceMinHeight) Candidates.Add(Index);
	}
	for (int32 Index = Candidates.Num() - 1; Index > 0; --Index) Candidates.Swap(Index, Stream.RandRange(0, Index));

	// Reserve long independent routes before tributaries can occupy their valleys.
	// Cache distance and outlet for each shared reach of the drainage tree.
	TArray<int32> Remaining;
	int32 TargetRivers = 0;
	auto MainArea = 0.0;
	for (int32 I = 0; I < Catchment.Num(); ++I)
	{
		const auto& Profile = Map.Profiles[I];
		const int32 Spacing = FMath::Max(MinSourceSpacing, Profile.SourceSpacing);
		const auto bRoom = !Profile.bKeepLandConnected || Catchment[I] >= FMath::Square(Spacing);
		const int32 Area = FMath::RoundToInt32(Catchment[I] * Profile.SourceDensityScale);
		const int32 Target = bRoom ? GetRiverTarget(Area) : 0;
		Remaining.Add(Target);
		TargetRivers += Target;
		if (Profile.StreamLength > 0) MainArea += Catchment[I];
	}
	const int32 MainTarget = FMath::RoundToInt32(MainArea * MainRiverDensity / TilesPerMillion);
	TArray<int32> Mouth, MainTrials, Distant;
	const auto PrefersLongRivers = [](const FRegionSettings& Profile) { return Profile.PreferredRiverSpan > 0; };
	if (MainTarget || Map.Profiles.ContainsByPredicate(PrefersLongRivers))
	{
		TArray<int32> Distance, Path, Crossings;
		Mouth.Init(INDEX_NONE, NumTiles);
		Distance.Init(0, NumTiles);
		constexpr int32 TrialsPerSpring = 8;
		const int32 Trials = TrialsPerSpring * GetRiverTarget(NumTiles);
		for (const int32 Index : Candidates)
		{
			if (Distant.Num() >= Trials) break;
			Path.Reset();
			int32 Current = Index;
			while (Current != INDEX_NONE && Mouth[Current] == INDEX_NONE && !IsWater[Current])
			{
				Path.Add(Current);
				Current = Downstream[Current];
			}
			const int32 Outlet = Current == INDEX_NONE ? Path.Last()
				: IsWater[Current] ? Current : Mouth[Current];
			int32 Steps = Current == INDEX_NONE ? 0 : Distance[Current];
			for (int32 I = Path.Num() - 1; I >= 0; --I)
			{
				Mouth[Path[I]] = Outlet;
				Distance[Path[I]] = ++Steps;
			}
			const auto& Profile = Map.At(Index);
			if (MainTarget && Profile.StreamLength && Distance[Index] >= MinMainRiverLength
				&& (!IsWater[Outlet] || LargeLakes.Contains(Body[Outlet])))
			{
				if (Profile.ReliefAmount > 0.f && Map.At(Outlet).bPreferFarm)
				{
					Crossings.Add(Index);
				}
				else
				{
					MainTrials.Add(Index);
				}
			}
			const auto Delta = Layout.ToTile(Outlet) - Layout.ToTile(Index);
			const auto Span = Map.Blend(Index, &FRegionSettings::PreferredRiverSpan);
			if (Span > 0.f && FMath::Max(FMath::Abs(Delta.X), FMath::Abs(Delta.Y)) >= Span) Distant.Add(Index);
		}
		Crossings.Append(MoveTemp(MainTrials));
		MainTrials = MoveTemp(Crossings);
	}

	// Follow every river down to water. Flow counts the rivers through a tile (2 or more after a join),
	// Length the distance from the source, so the river can widen.
	TArray<int32> Flow;
	Flow.Init(0, NumTiles);
	TArray<int32> Length;
	Length.Init(0, NumTiles);
	TArray<int32> Surface;
	Surface.Init(MAX_int32, NumTiles);
	// Every spring uphill of a rejected reach would have to take that same path.
	// Keep it out of the remaining trials without repeating the downstream walk.
	TBitArray<> Blocked(false, NumTiles);
	TBitArray<> Spring(false, NumTiles);
	TArray<int32> Sources;
	auto& Rivers = Context.Rivers;
	Rivers.Reset();
	TArray<int32> RiverDrops;
	TBitArray<> MainChannel(false, NumTiles);
	Context.MainRiverCount = 0;
	TSet<int32> MainOutlets;
	const auto TrySource = [&](int32 Candidate, bool bMain)
	{
		int32& Needed = Remaining[static_cast<int32>(Map.Primary(Candidate))];
		if (!Needed || Blocked[Candidate]) return;
		const auto& Profile = Map.At(Candidate);
		const int32 Spacing = FMath::Max(MinSourceSpacing, Profile.SourceSpacing);
		const auto Tile = Layout.ToTile(Candidate);
		if (Sources.ContainsByPredicate([&](int32 Source)
		{
			const auto Other = Layout.ToTile(Source);
			return FMath::Max(FMath::Abs(Other.X - Tile.X), FMath::Abs(Other.Y - Tile.Y)) < Spacing;
		})) return;

		TArray<int32> Path;
		int32 Current = Candidate;
		int32 OwnLength = 0;
		while (Current != INDEX_NONE && !IsWater[Current] && !Blocked[Current])
		{
			Path.Add(Current);
			if (Flow[Current] == 0) ++OwnLength;
			Current = Downstream[Current];
		}
		if (Current != INDEX_NONE && Blocked[Current])
		{
			for (const int32 Index : Path) Blocked[Index] = true;
			return;
		}
		if (OwnLength < FMath::Max(MinRiverLength, Profile.StreamLength)) return;
		if (bMain && (OwnLength != Path.Num() || OwnLength < MinMainRiverLength)) return;
		if (!bMain && Profile.StreamLength && OwnLength >= MinMainRiverLength) return;
		// Joining at another spring would turn that headwater into a midstream tile.
		if (OwnLength < Path.Num() && Spring[Path[OwnLength]] && Profile.bKeepLandConnected) return;

		// Reserve the path from the outlet back to the spring. Never cut a river
		// short on dry ground: release the whole tributary and try the next source.
		int32 First = OwnLength;
		while (First > 0)
		{
			const int32 Index = Path[First - 1];
			if (!CanFlood(Layout, Wet, Index, Map.At(Index), OpenLake)) break;
			Wet[Index] = true;
			--First;
		}
		if (First > 0)
		{
			for (int32 I = 0; I < First; ++I) Blocked[Path[I]] = true;
			for (int32 I = First; I < OwnLength; ++I) Wet[Path[I]] = false;
			return;
		}
		--Needed;

		// The bank height of the lake or sea it ends in, or its own when it runs off the map.
		const int32 Drop = Current != INDEX_NONE && BodyDrop[Current] != INDEX_NONE
			? BodyDrop[Current] : PickBankDrop(Context, Candidate);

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
		Spring[Candidate] = true;
		Sources.Add(Candidate);
		if (bMain)
		{
			++Context.MainRiverCount;
			MainOutlets.Add(Mouth[Candidate]);
			for (const int32 Index : Path) MainChannel[Index] = true;
		}
		Rivers.Add(MoveTemp(Path));
		RiverDrops.Add(Drop);
	};

	for (const int32 Index : MainTrials)
	{
		if (Context.MainRiverCount >= MainTarget) break;
		if (!MainOutlets.Contains(Mouth[Index])) TrySource(Index, true);
	}
	// Tributaries of a main river or a big lake get first pick, then other valleys.
	for (const int32 Index : Distant)
	{
		if (Sources.Num() >= TargetRivers) break;
		const int32 Outlet = Mouth[Index];
		if (MainOutlets.Contains(Outlet) || LargeLakes.Contains(Body[Outlet])) TrySource(Index, false);
	}
	for (const int32 Index : Distant)
	{
		if (Sources.Num() >= TargetRivers) break;
		TrySource(Index, false);
	}
	for (const int32 Index : Candidates)
	{
		if (Sources.Num() >= TargetRivers) break;
		TrySource(Index, false);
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

			const int32 Limit = MainChannel[Index] ? MaxMainRiverWidth
				: Map.At(Index).StreamLength > 0 ? MaxStreamWidth : MaxRiverWidth;
			const int32 Width = FMath::Min(Limit, 1 + Length[Index] / WidenEvery + (Flow[Index] > 1 ? 1 : 0));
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
				if (Side > 1 && !Wet[Layout.ToIndex(Tile + (Bank - Tile) / Side)]) continue;
				const auto& Profile = Map.At(BankIndex);
				if (Flow[BankIndex] && Profile.bKeepLandConnected) continue;
				// The path already bends often enough, so its banks may run on.
				constexpr auto bAllowLongRuns = true;
				if (!CanFlood(Layout, Wet, BankIndex, Profile, OpenLake, bAllowLongRuns)) continue;
				Wet[BankIndex] = true;
				// Never above the widened tile's own banks: with a flush river there is no level to spare.
				const int32 BankLevel = FMath::Min3(static_cast<int32>(Level), LandLevel[BankIndex] - Drop,
					LowestLandAround(BankIndex));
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

	ParallelTiles::Mutate(TEXT("Biomes"), Context, [&](int32 Index, FTileMutation& OutMutation) -> const TCHAR*
	{
		if (Context.Grid.GetTiles()[Index].IsWater()) return nullptr;

		const auto Height = Context.HeightField[Index];
		const auto Moisture = Context.MoistureField[Index];

		if (!Context.Regions.At(Index).bUseBiomeSettings)
		{
			const auto& Regions = Context.Regions;
			const auto& Pair = Regions.Tiles[Index];
			// Keep the same side of the noise field when the two weights exchange rank.
			const auto Detail = Context.DetailField[Index];
			const auto Roll = Pair.Primary < Pair.Secondary ? Detail : 1.f - Detail;
			const auto Id = Roll < Pair.Blend ? Pair.Secondary : Pair.Primary;
			const auto& Settings = Regions.Profile(Id);
			const auto bUpland = Moisture > Regions.Blend(Index, &FRegionSettings::UplandMoisture);
			const auto Type = bUpland ? Settings.Upland : Settings.Lowland;
			if (Type != EBiomeType::Water && FindBiome(Context, Type))
			{
				OutMutation.SetBiome(Type).SetMoisture(TileData::ToPercent(Moisture));
				return TEXT("Region biome");
			}
		}

		// Inside a biome's ranges the biome wins outright. Between two biomes the detail noise decides,
		// which gives ragged borders instead of straight lines along the range limits.
		const auto Blend = Context.Biomes->ResolveBiomeBlend(Height, Moisture);
		const UBiomeTypeData* Biome = (Blend.Secondary && Context.DetailField[Index] < Blend.BlendAlpha) ? Blend.Secondary : Blend.Primary;
		if (!Biome) return nullptr;

		OutMutation.SetBiome(Biome->BiomeType).SetMoisture(TileData::ToPercent(Moisture));
		return Biome == Blend.Primary ? TEXT("Closest biome") : TEXT("Border blend");
	});
}


/* Tile types */

void UTileTypePass::Execute(FTileGenerationContext& Context) const
{
	ParallelTiles::Mutate(TEXT("TileTypes"), Context, [&](int32 Index, FTileMutation& OutMutation) -> const TCHAR*
	{
		const auto& Data = Context.Grid.GetTiles()[Index];
		if (Data.IsWater()) return nullptr;

		const auto Wash = Context.Regions.MesaWeight(Index);
		const auto Above = Context.HeightField[Index] - Context.WaterLevel;
		if (Wash > 0.f && Above >= 0.f && Above < Wash * RegionRules::LandformNoisePerLevel)
		{
			const auto Sand = Above < Wash * RegionRules::WashDepthLevels * RegionRules::LandformNoisePerLevel;
			OutMutation.SetType(Sand ? ETileType::Sand : ETileType::Dirt);
			return TEXT("Dry channel and banks");
		}

		const auto* Biome = FindBiome(Context, Data.Biome);
		const UTilesGenerationRuleSet* RuleSet = Biome && Biome->TilesGenerationRuleSet ? Biome->TilesGenerationRuleSet : Context.DefaultRuleSet;

		const auto Noise = STileNoiseContext{ FMath::Clamp(Context.HeightField[Index], 0.f, 1.f),
			Context.MoistureField[Index], Context.DetailField[Index] };
		// A surface rule can suggest water for very low noise. Only the flood can
		// make it water, with a matching body or an unbroken path to an outlet.
		const auto Surface = RuleSet ? RuleSet->ResolveTileType(Noise) : ETileType::Grass;
		const auto Type = Surface == ETileType::Water ? ETileType::Grass : Surface;

		OutMutation.SetType(Type);
		return RuleSet ? TEXT("Biome rules") : TEXT("No rule set, default");
	});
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
	// The water solver takes a single upper bound. Tighten any smaller local steps
	// after each solve, rechecking only if this exposed new banks.
	TArray<uint8> Steps;
	Steps.SetNumUninitialized(Tiles.Num());
	constexpr int32 MaxLedgeStepLevels = 255;
	ParallelTiles::ForEach(TEXT("LedgeSteps"), Layout, [&](int32 Index)
	{
		const int32 Override = FMath::RoundToInt32(Context.Regions.Blend(Index, &FRegionSettings::MaxLedgeStep));
		const int32 Step = Override > 0 ? Override : MaxStep;
		Steps[Index] = static_cast<uint8>(FMath::Clamp(Step, 0, MaxLedgeStepLevels));
	});
	// A graded shore must also meet low ground behind it. Keep tall flights
	// outside the bank and leave a tile of approach between successive rises.
	const auto HillShore = [&](const FTileGenerationContext::FLakeBank& Bank)
	{
		return Context.Regions.Blend(Bank.Body, &FRegionSettings::HillAmount) > 0.f;
	};
	for (const auto& Bank : Context.LakeBanks)
	{
		if (HillShore(Bank)) Steps[Bank.Index] = FMath::Min<uint8>(Steps[Bank.Index], 1);
	}
	const auto BankLimit = [&](const FTileGenerationContext::FLakeBank& Bank)
	{
		int32 Limit = Levels[Bank.Body] + Bank.MaxRise;
		if (!Bank.MaxRise || !HillShore(Bank)) return Limit;
		constexpr int32 ApproachTiles = 2;
		const auto Tile = Layout.ToTile(Bank.Index);
		for (int32 Y = -ApproachTiles; Y <= ApproachTiles; ++Y)
		{
			for (int32 X = -ApproachTiles; X <= ApproachTiles; ++X)
			{
				const auto Near = Tile + FIntPoint(X, Y);
				if (!Layout.Contains(Near)) continue;
				const int32 I = Layout.ToIndex(Near);
				if (!IsWater[I]) Limit = FMath::Min(Limit, Levels[I] + 1);
			}
		}
		return Limit;
	};
	uint8 Largest = 0, Smallest = MaxLedgeStepLevels;
	for (const uint8 Step : Steps)
	{
		Largest = FMath::Max(Largest, Step);
		Smallest = FMath::Min(Smallest, Step);
	}
	const auto Clamp = [&]()
	{
		int32 Changed = 0;
		for (;;)
		{
			// A merge can raise the bank and a tributary can lower the lake. Recheck
			// the short list against the actual surface before settling the steps.
			for (const auto& Bank : Context.LakeBanks)
			{
				if (IsWater[Bank.Index]) continue;
				const int32 Limit = BankLimit(Bank);
				if (Levels[Bank.Index] <= Limit) continue;
				Levels[Bank.Index] = static_cast<uint8>(Limit);
				++Changed;
			}
			Changed += TileAlgorithms::ClampLevelsWithWater(Levels, Layout.Size, Largest, WaterRules);
			if (Context.LakeBanks.ContainsByPredicate([&](const auto& Bank)
			{
				return !IsWater[Bank.Index] && Levels[Bank.Index] > BankLimit(Bank);
			})) continue;
			if (Smallest == Largest) return Changed;

			// The common clamp has already settled all edges allowing Largest.
			// Only propagate from a stricter edge when it actually lowered a tile.
			TArray<int32> Lowered;
			const auto LimitEdge = [&](int32 A, int32 B)
			{
				if (Levels[A] == Levels[B]) return;
				if (Levels[A] > Levels[B]) Swap(A, B);
				const int32 Limit = Levels[A] + FMath::Min(Steps[A], Steps[B]);
				if (Levels[B] <= Limit) return;
				Levels[B] = static_cast<uint8>(Limit);
				Lowered.Add(B);
			};
			const int32 Width = Layout.Size.X;
			for (int32 I = 0; I < Levels.Num(); ++I)
			{
				if (Steps[I] == Largest) continue;
				if (I >= Width) LimitEdge(I, I - Width);
				if (I % Width) LimitEdge(I, I - 1);
				if (I + Width < Levels.Num() && Steps[I + Width] == Largest) LimitEdge(I, I + Width);
				if (I % Width < Width - 1 && Steps[I + 1] == Largest) LimitEdge(I, I + 1);
			}
			auto bWaterChanged = false;
			for (int32 Head = 0; Head < Lowered.Num(); ++Head)
			{
				const int32 I = Lowered[Head];
				bWaterChanged |= IsWater[I];
				const auto Tile = Layout.ToTile(I);
				for (const auto& Offset : FTileGrid::GetCardinalOffsets())
				{
					if (!Layout.Contains(Tile + Offset)) continue;
					const int32 J = Layout.ToIndex(Tile + Offset);
					LimitEdge(I, J);
					bWaterChanged |= IsWater[J] && Levels[J] > Levels[I];
				}
			}
			Changed += Lowered.Num();
			if (!bWaterChanged) return Changed;
		}
	};

	Clamp();

	// Merge terraces that are too small, then clamp again: a merge can put a tile two levels from a
	// neighbour, and a clamp can leave a new small piece behind, so repeat until both are settled.
	TArray<bool> IsLand;
	IsLand.SetNumUninitialized(Tiles.Num());
	ParallelTiles::ForEach(TEXT("TerraceLand"), Layout, [&](int32 Index)
	{
		// Narrow contours on steep rock are the face itself. Merging them erodes the tips
		// and keeps creating new small shelves for all eight rounds.
		IsLand[Index] = Tiles[Index].IsGenerated() && !Tiles[Index].IsWater()
			&& Levels[Index] <= Context.Regions.Blend(Index, &FRegionSettings::TreeLine);
	});

	// A shelf at the foot of a tall ledge needs room for a flight and its approaches.
	TArray<bool> Ledges;
	if (Largest > 1)
	{
		Ledges.SetNumUninitialized(Tiles.Num());
		for (int32 I = 0; I < Tiles.Num(); ++I)
		{
			Ledges[I] = IsLand[I] && Steps[I] > 1;
			IsLand[I] &= !Ledges[I];
		}
	}

	TArray<bool> Merged;
	Merged.Init(false, Tiles.Num());
	TArray<uint8> BeforeMerge;
	auto bMergeLand = true;
	auto bMergeLedges = !Ledges.IsEmpty();
	constexpr int32 MaxRounds = 8;
	for (int32 Round = 0; Round < MaxRounds && MinTerraceSize > 1; ++Round)
	{
		BeforeMerge = Levels;
		int32 MergedTiles = 0;
		if (bMergeLand)
		{
			MergedTiles += TileAlgorithms::MergeSmallAreas(Levels, IsLand, Layout.Size, MinTerraceSize);
		}
		if (bMergeLedges)
		{
			MergedTiles += TileAlgorithms::MergeSmallAreas(Levels, Ledges, Layout.Size, MinTerraceSize * Largest);
		}
		if (!MergedTiles) break;
		for (int32 I = 0; I < Levels.Num(); ++I) if (Levels[I] != BeforeMerge[I]) Merged[I] = true;
		Clamp();

		// A settled set of terraces only needs another merge if a neighbouring cut
		// changed one of its levels. Stop when a merge and clamp cancel out.
		bMergeLand = false;
		bMergeLedges = false;
		for (int32 I = 0; I < Levels.Num(); ++I)
		{
			if (Levels[I] == BeforeMerge[I]) continue;
			bMergeLand |= IsLand[I];
			bMergeLedges |= !Ledges.IsEmpty() && Ledges[I];
			if (bMergeLand && bMergeLedges) break;
		}
		if (!bMergeLand && !bMergeLedges) break;
	}

	for (int32 Index = 0; Index < Levels.Num(); ++Index)
	{
		if (Levels[Index] == Tiles[Index].Height) continue;
		const auto* Reason = Merged[Index] ? TEXT("Too small for a terrace")
			: TEXT("Bank or ledge above its limit");
		Context.Mutate(Layout.ToTile(Index), FTileMutation().SetHeight(Levels[Index]), Reason);
	}
}


/* Shores */

void UShorePass::Execute(FTileGenerationContext& Context) const
{
	const auto& Layout = Context.GetLayout();

	// Collect first, change after: otherwise a new shore tile could influence its neighbours' decision.
	using FTypeChange = TPair<FIntPoint, ETileType>;
	const auto Changes = ParallelTiles::Collect<FTypeChange>(TEXT("Shores"), Layout, [&](int32 Index, TArray<FTypeChange>& OutChanges)
	{
		const auto Tile = Layout.ToTile(Index);
		const auto& Data = Context.Grid.GetTiles()[Index];
		if (Data.IsWater() || !Context.Grid.HasNeighborOfType(Tile, ETileType::Water)) return;

		const auto* Biome = FindBiome(Context, Data.Biome);
		if (!Biome || Biome->ShoreTile == ETileType::Water || Biome->ShoreTile == ETileType::ETileType_MAX) return;

		OutChanges.Emplace(Tile, Biome->ShoreTile);
	});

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

	using FTypeChange = TPair<FIntPoint, ETileType>;
	const auto Changes = ParallelTiles::Collect<FTypeChange>(TEXT("Smoothing"), Layout, [&](int32 Index, TArray<FTypeChange>& OutChanges)
	{
		const auto Tile = Layout.ToTile(Index);
		const auto& Data = Context.Grid.GetTiles()[Index];

		// Water and shores keep their shape: they are handled by their own passes.
		if (Data.IsWater() || Context.Grid.HasNeighborOfType(Tile, ETileType::Water)) return;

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

		if (TotalNeighbors <= 1 || SameNeighbors > 1) return;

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
			return;
		}
		OutChanges.Emplace(Tile, Replacement);
	});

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

	ParallelTiles::Mutate(TEXT("Fertility"), Context, [&](int32 Index, FTileMutation& OutMutation) -> const TCHAR*
	{
		const auto& Data = Context.Grid.GetTiles()[Index];
		if (!Data.IsGenerated()) return nullptr;

		const auto* Biome = FindBiome(Context, Data.Biome);
		const auto BaseFertility = Biome ? static_cast<float>(Biome->BaseFertility) : 0.f;
		const auto Soil = Context.Biomes->GetSoilFertility(Data.Type);

		// The stored moisture, not the noise field, so the same formula works later for runtime changes.
		const auto MoistureFactor = FMath::Lerp(DryFactor, WetFactor, Data.Moisture / 100.f);

		const auto Fertility = BaseFertility * Soil * MoistureFactor;
		OutMutation.SetFertility(TileData::ToPercent(Fertility / 100.f));
		return Soil > 0.f ? TEXT("Biome, soil and moisture") : TEXT("Nothing grows on this surface");
	});
}


/* Slopes */

void USlopePass::Execute(FTileGenerationContext& Context) const
{
	const auto& Grid = Context.Grid;
	const auto& Layout = Context.GetLayout();

	constexpr uint32 SlopeNoiseSalt = 0x51097E5Au;
	auto Stream = Context.MakeStream(SlopeNoiseSalt);
	const auto NoiseOffset = FVector2D(Stream.FRandRange(0.f, SeedOffsetRange), Stream.FRandRange(0.f, SeedOffsetRange));

	// Corners are numbered like tiles: corner (X, Y) is the north-west corner of tile (X, Y).
	const auto IsSoft = [this, &NoiseOffset](const FIntPoint& InCorner)
	{
		return Perlin01(FVector2D(InCorner.X * NoiseScale + NoiseOffset.X, InCorner.Y * NoiseScale + NoiseOffset.Y)) < SlopeAmount;
	};

	// Every tile is decided from the grid as it was before the pass: only Slope changes, and no
	// decision reads it, so the order does not matter.
	using FSlopeChange = TPair<FIntPoint, uint8>;
	const auto Slopes = ParallelTiles::Collect<FSlopeChange>(TEXT("Slopes"), Layout, [&](int32 Index, TArray<FSlopeChange>& OutSlopes)
	{
		const auto Tile = Layout.ToTile(Index);
		const auto& Data = Grid.GetTiles()[Index];
		if (!CanChangeShape(Data) || Data.IsSlope()) return;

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
		if (Shape == ETileSlopeShape::Flat || Shape == ETileSlopeShape::Invalid) return;
		OutSlopes.Add({ Tile, Mask });
	});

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

namespace TileRamps
{
	constexpr uint32 RampPlacementSalt = 0x4A3B9001u;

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
			return Data && CanChangeShape(*Data) && !Data->IsSlope() && Data->Height == Base
				&& !Reserved[Context.ToIndex(Tile)];
		};

		// Leave room to walk past the landing. A bend across the neck of a shelf
		// can disconnect the very area it was meant to serve.
		if (Rise > 1 && Turn)
		{
			for (int32 Back = 1; Back <= Rise; ++Back)
			{
				const auto Row = Edge.Foot - Edge.Up * Back;
				constexpr int32 LandingClearanceBeforeTiles = 2;
				for (int32 Across = -LandingClearanceBeforeTiles; Across <= 1; ++Across)
				{
					if (!Clear(Row + Side * Across)) return false;
				}
			}
		}

		struct FStep
		{
			FIntPoint Tile;
			FIntPoint Direction;
			int32 Level;
		};
		constexpr int32 InlineFlightStepCapacity = 6;
		TArray<FStep, TInlineAllocator<InlineFlightStepCapacity>> Steps;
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
			constexpr int32 ExtraLandingStepLevel = 2;
			if (Level == ExtraLandingStepLevel)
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
		constexpr int32 PocketRiseBucketCount = 256;
		TArray<FApproach> Pending[PocketRiseBucketCount];
		int32 Cost = PocketRiseBucketCount;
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

	// A landing can cut a bank after Terraces. Reapply just the zero-cost constraints:
	// all land and ramps stay fixed while connected water follows the lowered bank.
	void SettleWater(FTileGenerationContext& Context)
	{
		const auto Tiles = Context.Grid.GetTiles();
		const auto& Layout = Context.GetLayout();
		if (Context.WaterBody.Num() != Tiles.Num()) return;
		TArray<uint8> Levels;
		TArray<bool> Water;
		Levels.Reserve(Tiles.Num());
		Water.Reserve(Tiles.Num());
		for (const auto& Tile : Tiles)
		{
			Levels.Add(Tile.Height);
			Water.Add(Tile.IsWater());
		}
		const TileAlgorithms::FWaterLevelRules Rules{ Water, Context.WaterBody, Context.WaterNeverAbove };
		if (!TileAlgorithms::ClampLevelsWithWater(Levels, Layout.Size, MAX_uint8, Rules)) return;
		for (int32 I = 0; I < Tiles.Num(); ++I)
		{
			if (Tiles[I].Height == Levels[I]) continue;
			Context.Mutate(Layout.ToTile(I), FTileMutation().SetHeight(Levels[I]), TEXT("Bank cut by a landing"));
		}
	}

	void PlaceFlights(FTileGenerationContext& Context)
	{
		const auto& Grid = Context.Grid;
		const auto& Layout = Context.GetLayout();
		TArray<int32> Areas;
		const int32 Count = TileReachability::ComputeWalkRegions(Grid, Areas);
		if (Count <= 1) return;

		// Join walkable areas in seed order. Union by size avoids flooding the whole map again
		// for every new ramp. Check actual corner connections once after all the cuts.
		TArray<int32> Parents;
		Parents.Init(-1, Count);
		const auto Root = [&Parents](int32 Area)
		{
			while (Parents[Area] >= 0) Area = Parents[Area];
			return Area;
		};
		auto Edges = ParallelTiles::Collect<FEdge>(TEXT("LedgeEdges"), Layout, [&](int32 Index, TArray<FEdge>& OutEdges)
		{
			if (Areas[Index] == INDEX_NONE || Grid.GetTiles()[Index].IsSlope()) return;
			const auto Tile = Layout.ToTile(Index);
			for (const auto& Offset : FTileGrid::GetCardinalOffsets())
			{
				const auto Next = Tile + Offset;
				if (!Layout.Contains(Next) || Areas[Layout.ToIndex(Next)] == INDEX_NONE) continue;
				const auto& High = Grid.GetTile(Next);
				if (High.IsSlope() || High.Height <= Grid.GetTiles()[Index].Height) continue;
				OutEdges.Add({ Tile, Offset });
			}
		});

		auto Stream = Context.MakeStream(RampPlacementSalt);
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
	}

	bool HasTallLedges(const FTileGrid& Grid)
	{
		const auto Tiles = Grid.GetTiles();
		const int32 Width = Grid.GetLayout().Size.X;
		for (int32 I = 0; I < Tiles.Num(); ++I)
		{
			if (!TileReachability::IsWalkable(Tiles[I])) continue;
			const auto Tall = [&](int32 Other)
			{
				return TileReachability::IsWalkable(Tiles[Other])
					&& FMath::Abs(Tiles[I].Height - Tiles[Other].Height) > 1;
			};
			if ((I >= Width && Tall(I - Width)) || (I % Width && Tall(I - 1))) return true;
		}
		return false;
	}
}

void URampPass::Execute(FTileGenerationContext& Context) const
{
	if (TileRamps::HasTallLedges(Context.Grid))
	{
		TileRamps::PlaceFlights(Context);
		TileRamps::JoinPockets(Context);
		TileRamps::SettleWater(Context);
	}

	const auto& Map = Context.Regions;
	ParallelTiles::Mutate(TEXT("TreeLine"), Context, [&](int32 Index, FTileMutation& OutMutation) -> const TCHAR*
	{
		const auto& Data = Context.Grid.GetTiles()[Index];
		if (Data.IsWater()) return nullptr;
		const auto Level = TileData::GetTopLevel(Data);
		const auto Tree = Map.Blend(Index, &FRegionSettings::TreeLine);
		const auto Snow = Map.Blend(Index, &FRegionSettings::SnowLine);
		if (Level <= Tree && Level <= Snow) return nullptr;
		OutMutation.SetType(ETileType::Rock).SetBiome(Map.At(Index).Upland).SetFertility(0);
		return Level > Snow ? TEXT("Snow line") : TEXT("Tree line");
	});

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

	const auto Candidates = ParallelTiles::Collect<FCandidate>(TEXT("RampPlaces"), Layout, [&](int32 Index, TArray<FCandidate>& OutCandidates)
	{
		const auto Tile = Layout.ToTile(Index);
		if (Regions[Index] == INDEX_NONE) return;

		for (const auto& Offset : FTileGrid::GetCardinalOffsets())
		{
			if (!CanPlace(Tile, Offset)) continue;

			const int32 HighRegion = Regions[Layout.ToIndex(Tile + Offset)];
			if (HighRegion == Regions[Index]) continue;
			OutCandidates.Add({ Tile, Offset, Regions[Index], HighRegion });
		}
	});

	TArray<bool> Reached;
	Reached.Init(false, NumRegions);
	for (const int32 Start : IslandStart) Reached[Start] = true;

	auto Stream = Context.MakeStream(TileRamps::RampPlacementSalt);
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
