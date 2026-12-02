// The Resources pass: trees, rocks, bushes and forage on the finished map. Declared in
// TileGenerationPasses.h.

#include "Generation/TileGenerationPasses.h"

#include "Generation/TileGenerationContext.h"
#include "ResourceRules.h"
#include "ResourceType.h"
#include "TileFarmSites.h"
#include "TileReachability.h"

#include "Misc/Crc.h"

DEFINE_LOG_CATEGORY_STATIC(LogTileResources, Log, All);


namespace TileResourcePassPrivate
{
	uint32 HashTile(uint32 InSeed, uint32 InSalt, int32 InIndex)
	{
		return MurmurFinalize32(HashCombineFast(HashCombineFast(InSeed, InSalt), static_cast<uint32>(InIndex)));
	}

	// 0..1 from the top 24 bits of a hash.
	float ToUnit(uint32 InHash)
	{
		return static_cast<float>(InHash >> 8) * (1.f / 16777216.f);
	}

	float ClumpNoise(const FVector2D& InPoint)
	{
		return FMath::Clamp(FMath::PerlinNoise2D(InPoint) * 0.5f + 0.5f, 0.f, 1.f);
	}

	bool CanHoldResource(const FTileData& InTile)
	{
		return ResourceRules::CanStandOn(InTile) && !InTile.HasFlag(ETileFlags::Occupied);
	}

	// A neighbour lower than the tile that cannot be walked down to: the tile is the top of a cliff.
	bool IsCliffTop(const FTileGrid& InGrid, const FIntPoint& InTile)
	{
		const FTileData& Tile = InGrid.GetTile(InTile);
		for (const FIntPoint& Offset : FTileGrid::GetCardinalOffsets())
		{
			const FTileData* Neighbor = InGrid.FindTile(InTile + Offset);
			if (!Neighbor || !Neighbor->IsGenerated()) continue;
			if (TileData::GetTopLevel(*Neighbor) < Tile.Height && !TileReachability::CanStep(Tile, *Neighbor, Offset)) return true;
		}
		return false;
	}

	// A distance from a distance field; "none on the map" counts as infinitely far.
	bool IsDistanceInRange(int32 InDistance, int32 InMin, int32 InMax)
	{
		if (InDistance == INDEX_NONE) return InMax <= 0;
		return InDistance >= InMin && (InMax <= 0 || InDistance <= InMax);
	}

	// Walkable flood fill from the tiles already in InOutQueue, over tiles InIsBlocked lets through.
	// Marks what it reaches in InOutReached; the queue's tiles must be marked already.
	template <typename IsBlockedType>
	void Flood(const FTileGrid& InGrid, TArray<int32>& InOutQueue, TArray<bool>& InOutReached, IsBlockedType&& InIsBlocked)
	{
		const FTileGridLayout& Layout = InGrid.GetLayout();
		for (int32 Head = 0; Head < InOutQueue.Num(); ++Head)
		{
			const int32 Index = InOutQueue[Head];
			const FIntPoint Tile = Layout.ToTile(Index);
			for (const FIntPoint& Offset : FTileGrid::GetCardinalOffsets())
			{
				const FIntPoint Next = Tile + Offset;
				if (!Layout.Contains(Next)) continue;
				const int32 NextIndex = Layout.ToIndex(Next);
				if (InOutReached[NextIndex] || InIsBlocked(NextIndex)) continue;
				if (!TileReachability::CanStep(InGrid.GetTiles()[Index], InGrid.GetTiles()[NextIndex], Offset)) continue;
				InOutReached[NextIndex] = true;
				InOutQueue.Add(NextIndex);
			}
		}
	}

	// The blocked tiles on a walk from InStart to any tile InIsGoal accepts that crosses as few blocked
	// tiles as possible (a 0-1 search: free steps cost 0, blocked ones 1). Empty when no goal can be
	// reached at all, or when none is in the way.
	template <typename IsBlockedType, typename IsGoalType>
	TArray<int32> FindFewestBlockers(const FTileGrid& InGrid, int32 InStart, IsBlockedType&& InIsBlocked, IsGoalType&& InIsGoal)
	{
		const FTileGridLayout& Layout = InGrid.GetLayout();
		TArray<int32> Cost;
		Cost.Init(MAX_int32, Layout.NumTiles());
		TArray<int32> Parent;
		Parent.Init(INDEX_NONE, Layout.NumTiles());

		TArray<int32> Current = { InStart };
		TArray<int32> Next;
		Cost[InStart] = 0;
		for (int32 Layer = 0; !Current.IsEmpty(); ++Layer)
		{
			for (int32 Head = 0; Head < Current.Num(); ++Head)
			{
				const int32 Index = Current[Head];
				if (Cost[Index] != Layer) continue;

				if (InIsGoal(Index))
				{
					TArray<int32> Blockers;
					for (int32 Step = Index; Step != INDEX_NONE; Step = Parent[Step])
					{
						if (InIsBlocked(Step)) Blockers.Add(Step);
					}
					return Blockers;
				}

				const FIntPoint Tile = Layout.ToTile(Index);
				for (const FIntPoint& Offset : FTileGrid::GetCardinalOffsets())
				{
					const FIntPoint NextTile = Tile + Offset;
					if (!Layout.Contains(NextTile)) continue;
					const int32 NextIndex = Layout.ToIndex(NextTile);
					if (!TileReachability::CanStep(InGrid.GetTiles()[Index], InGrid.GetTiles()[NextIndex], Offset)) continue;

					const int32 NextCost = Layer + (InIsBlocked(NextIndex) ? 1 : 0);
					if (NextCost >= Cost[NextIndex]) continue;
					Cost[NextIndex] = NextCost;
					Parent[NextIndex] = Index;
					(NextCost == Layer ? Current : Next).Add(NextIndex);
				}
			}
			Swap(Current, Next);
			Next.Reset();
		}
		return TArray<int32>();
	}
}


void UResourcePass::Execute(FTileGenerationContext& Context) const
{
	using namespace TileResourcePassPrivate;

	Context.Resources.Reset();

	const FTileGrid& Grid = Context.Grid;
	const FTileGridLayout& Layout = Context.GetLayout();
	const int32 NumTiles = Layout.NumTiles();
	if (!ResourceSet || NumTiles == 0) return;

	TArray<int32> WaterDistance;
	TileFarmSites::ComputeDistanceField(Grid, [](const FTileData& Tile) { return Tile.IsWater(); }, WaterDistance);
	TArray<int32> RoadDistance;
	TileFarmSites::ComputeDistanceField(Grid, [](const FTileData& Tile) { return Tile.Type == ETileType::Road; }, RoadDistance);

	// The plots kept clear: good sites (or all), and the chosen one.
	TArray<FTileFarmSite> KeptSites;
	for (const FTileFarmSite& Site : Context.FarmSites)
	{
		if (bKeepAllSitesClear || Site.IsGood(Context.FarmSiteSettings)) KeptSites.Add(Site);
	}
	if (Context.ChosenFarmSite != FIntPoint::NoneValue && Layout.Contains(Context.ChosenFarmSite)
		&& !KeptSites.ContainsByPredicate([&Context](const FTileFarmSite& Site) { return Site.Min == Context.ChosenFarmSite; }))
	{
		FTileFarmSite& Chosen = KeptSites.AddDefaulted_GetRef();
		Chosen.Min = Context.ChosenFarmSite;
		Chosen.Size = FMath::Max(2, Context.FarmSiteSettings.PlotSize);
	}

	TArray<bool> Reserved;
	Reserved.Init(false, NumTiles);
	for (const FTileFarmSite& Site : KeptSites)
	{
		const FIntPoint Min = Site.Min - FIntPoint(SiteMargin, SiteMargin);
		const FIntPoint Max = Site.GetMax() + FIntPoint(SiteMargin, SiteMargin);
		for (int32 Y = FMath::Max(0, Min.Y); Y <= FMath::Min(Layout.Size.Y - 1, Max.Y); ++Y)
		{
			for (int32 X = FMath::Max(0, Min.X); X <= FMath::Min(Layout.Size.X - 1, Max.X); ++X)
			{
				Reserved[Layout.ToIndex(FIntPoint(X, Y))] = true;
			}
		}
	}

	// Placement, type by type. ResourceAt points into Placed; a dropped resource keeps its slot with no type.
	const uint32 PassSeed = static_cast<uint32>(Context.MakeStream(0x7E50A2C3u).GetInitialSeed());
	TArray<FTileResource> Placed;
	TArray<int32> ResourceAt;
	ResourceAt.Init(INDEX_NONE, NumTiles);
	TArray<TPair<uint32, int32>> Candidates;
	TBitArray<> OwnType;

	for (UResourceTypeData* Type : ResourceSet->Types)
	{
		if (!Type) continue;

		const FString IdText = Type->GetResourceId().ToString();
		const uint32 TypeSalt = FCrc::StrCrc32(*IdText);
		const FVector2D ClumpOffset(ToUnit(HashTile(PassSeed, TypeSalt, -1)) * 1000.f, ToUnit(HashTile(PassSeed, TypeSalt, -2)) * 1000.f);

		Candidates.Reset();
		for (int32 Index = 0; Index < NumTiles; ++Index)
		{
			const FTileData& Tile = Grid.GetTiles()[Index];
			if (ResourceAt[Index] != INDEX_NONE || Reserved[Index] || !CanHoldResource(Tile)) continue;
			if (!Type->AllowedTiles.Contains(Tile.Type)) continue;
			if (Tile.Fertility < Type->MinFertility || Tile.Fertility > Type->MaxFertility) continue;
			if (Tile.Moisture < Type->MinMoisture || Tile.Moisture > Type->MaxMoisture) continue;
			if (!IsDistanceInRange(WaterDistance[Index], Type->MinWaterDistance, Type->MaxWaterDistance)) continue;
			if (!IsDistanceInRange(RoadDistance[Index], Type->MinRoadDistance, 0)) continue;

			float Chance = Type->GetDensity(Tile.Biome);
			if (Chance <= 0.f) continue;

			const FIntPoint TileCoords = Layout.ToTile(Index);
			if (Type->Clumping > 0.f)
			{
				const float Noise = ClumpNoise(FVector2D(TileCoords.X * Type->ClumpScale + ClumpOffset.X, TileCoords.Y * Type->ClumpScale + ClumpOffset.Y));
				Chance *= FMath::Lerp(1.f, FMath::SmoothStep(0.45f, 0.55f, Noise) * 2.f, Type->Clumping);
			}
			if (ToUnit(HashTile(PassSeed, TypeSalt, Index)) >= Chance) continue;
			if (Type->bAvoidCliffEdges && IsCliffTop(Grid, TileCoords)) continue;

			Candidates.Emplace(HashTile(PassSeed, TypeSalt ^ 0x9E3779B9u, Index), Index);
		}

		// A random order, so spacing keeps a random subset instead of favouring the first rows.
		Candidates.Sort([](const TPair<uint32, int32>& A, const TPair<uint32, int32>& B)
		{
			return A.Key != B.Key ? A.Key < B.Key : A.Value < B.Value;
		});

		const int32 Spacing = FMath::Max(1, Type->MinSpacing);
		const int32 SpacingSquared = Spacing * Spacing;
		OwnType.Init(false, NumTiles);
		for (const TPair<uint32, int32>& Candidate : Candidates)
		{
			const FIntPoint Tile = Layout.ToTile(Candidate.Value);
			bool bTooClose = false;
			for (int32 DY = -(Spacing - 1); DY < Spacing && !bTooClose; ++DY)
			{
				for (int32 DX = -(Spacing - 1); DX < Spacing && !bTooClose; ++DX)
				{
					if (DX * DX + DY * DY >= SpacingSquared) continue;
					const FIntPoint Other = Tile + FIntPoint(DX, DY);
					bTooClose = Layout.Contains(Other) && OwnType[Layout.ToIndex(Other)];
				}
			}
			if (bTooClose) continue;

			OwnType[Candidate.Value] = true;
			ResourceAt[Candidate.Value] = Placed.Num();

			FTileResource& Resource = Placed.AddDefaulted_GetRef();
			Resource.Tile = Tile;
			Resource.Type = Type;
			Resource.Variant = Type->Meshes.IsEmpty() ? 0 : static_cast<uint8>(HashTile(PassSeed, TypeSalt ^ 0x51ED270Bu, Candidate.Value) % FMath::Min(Type->Meshes.Num(), 256));
			Resource.Seed = static_cast<int32>(HashTile(PassSeed, TypeSalt ^ 0x2C1B3C6Du, Candidate.Value));
		}
	}

	// Every kept site that could reach a road before must still reach one.
	const auto IsBlocked = [&Placed, &ResourceAt](int32 InIndex)
	{
		const int32 Slot = ResourceAt[InIndex];
		return Slot != INDEX_NONE && Placed[Slot].Type && Placed[Slot].Type->bBlocksMovement;
	};
	int32 Cleared = 0;
	{
		TArray<int32> Roads;
		for (int32 Index = 0; Index < NumTiles; ++Index)
		{
			if (Grid.GetTiles()[Index].Type == ETileType::Road) Roads.Add(Index);
		}

		if (!Roads.IsEmpty() && !KeptSites.IsEmpty())
		{
			TArray<bool> ReachedBefore;
			ReachedBefore.Init(false, NumTiles);
			TArray<bool> ReachedAfter;
			ReachedAfter.Init(false, NumTiles);
			for (const int32 Index : Roads)
			{
				ReachedBefore[Index] = true;
				ReachedAfter[Index] = true;
			}

			TArray<int32> Queue = Roads;
			Flood(Grid, Queue, ReachedBefore, [](int32) { return false; });
			Queue = Roads;
			Flood(Grid, Queue, ReachedAfter, IsBlocked);

			for (const FTileFarmSite& Site : KeptSites)
			{
				if (!Layout.Contains(Site.Min)) continue;
				const int32 Start = Layout.ToIndex(Site.Min);
				if (!ReachedBefore[Start] || ReachedAfter[Start]) continue;

				const TArray<int32> Blockers = FindFewestBlockers(Grid, Start, IsBlocked, [&ReachedAfter](int32 Index) { return ReachedAfter[Index]; });
				for (const int32 Index : Blockers)
				{
					Placed[ResourceAt[Index]].Type = nullptr;
					ResourceAt[Index] = INDEX_NONE;
					++Cleared;
				}

				// The site's area joins the network through the cleared path.
				ReachedAfter[Start] = true;
				Queue.Reset();
				Queue.Add(Start);
				Flood(Grid, Queue, ReachedAfter, IsBlocked);
			}
		}
	}

	// Kept resources in grid order, then their tiles marked.
	Placed.RemoveAll([](const FTileResource& Resource) { return Resource.Type == nullptr; });
	Placed.Sort([&Layout](const FTileResource& A, const FTileResource& B) { return Layout.ToIndex(A.Tile) < Layout.ToIndex(B.Tile); });

	TMap<FName, int32> Counts;
	for (const FTileResource& Resource : Placed)
	{
		const FName Id = Resource.Type->GetResourceId();
		Context.Mutate(Resource.Tile, FTileMutation().SetFlag(ETileFlags::Occupied, true), Id);
		++Counts.FindOrAdd(Id);
	}

	FString Summary;
	for (const TPair<FName, int32>& Count : Counts)
	{
		Summary += FString::Printf(TEXT("%s%s %d"), Summary.IsEmpty() ? TEXT("") : TEXT(", "), *Count.Key.ToString(), Count.Value);
	}
	UE_LOG(LogTileResources, Log, TEXT("Seed %d: %d resources (%s), %d cleared to keep farm sites joined to the roads"),
		Context.Seed, Placed.Num(), Summary.IsEmpty() ? TEXT("none") : *Summary, Cleared);

	Context.Resources = MoveTemp(Placed);
}
