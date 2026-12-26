#include "RegionLooks.h"

#include "RegionRules.h"
#include "TileData.h"
#include "TileGrid.h"

#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"


namespace RegionLooks
{
	// Separate draws from one instance seed.
	constexpr uint32 RegionLookPickSalt = 0x52474C31u;
	constexpr uint32 RegionLookChoiceSalt = 0x52474C32u;
	constexpr uint32 RegionLookCoverSalt = 0x52474C33u;
	constexpr uint32 RegionLookRockSalt = 0x52474C34u;
	constexpr uint32 RegionLookSizeSalt = 0x52474C35u;

	const FRegionSettings& Pick(const RegionRules::FLayout& Layout, const FIntPoint& Tile, uint32 Seed)
	{
		const auto Pair = Layout.Sample(Tile);
		auto Left = FRandomStream(HashCombineFast(Seed, RegionLookPickSalt)).FRand();
		for (int32 I = 0; I < Layout.Profiles.Num(); ++I)
		{
			Left -= Pair.Weights[I];
			if (Left < 0.f) return Layout.Profiles[I];
		}
		return Layout.Profile(Pair.Primary);
	}

	FSoftObjectPath Material(const FRegionSettings& Profile, const FSoftObjectPath& Source, uint32 Seed)
	{
		const auto* Swap = Profile.Materials.FindByPredicate([&](const auto& Entry)
		{
			return Entry.From.ToSoftObjectPath() == Source;
		});
		if (!Swap || Swap->To.IsEmpty()) return FSoftObjectPath();

		const auto Choice = FRandomStream(HashCombineFast(Seed, RegionLookChoiceSalt)).RandHelper(Swap->To.Num());
		return Swap->To[Choice].ToSoftObjectPath();
	}

	const FRegionRock* Rock(const FRegionSettings& Profile, const FSoftObjectPath& Source, int32 Level,
		bool bNearWater, uint32 Seed)
	{
		if (!Profile.ReplacedRocks.ContainsByPredicate([&](const auto& Each) { return Each.ToSoftObjectPath() == Source; }))
		{
			return nullptr;
		}
		const auto Weight = [&](const FRegionRock& InRock)
		{
			if (InRock.bOnlyAboveSnowLine && Level < Profile.SnowLine) return 0.f;
			return bNearWater ? InRock.WaterWeight : InRock.Weight;
		};
		auto Total = 0.f;
		for (const auto& Each : Profile.Rocks) Total += Weight(Each);
		if (Total <= 0.f) return nullptr;

		auto Left = FRandomStream(HashCombineFast(Seed, RegionLookRockSalt)).FRand() * Total;
		const FRegionRock* Last = nullptr;
		for (const auto& Each : Profile.Rocks)
		{
			if (Weight(Each) <= 0.f) continue;
			Last = &Each;
			Left -= Weight(Each);
			if (Left < 0.f) break;
		}
		return Last;
	}

	bool IsNearWater(const FTileGrid& Grid, const FIntPoint& Tile)
	{
		constexpr int32 ReachTiles = 3;
		for (int32 Y = -ReachTiles; Y <= ReachTiles; ++Y)
		{
			for (int32 X = -ReachTiles; X <= ReachTiles; ++X)
			{
				const auto* Data = Grid.FindTile(Tile + FIntPoint(X, Y));
				if (Data && Data->IsWater()) return true;
			}
		}
		return false;
	}

	double RockScale(const FBox& Replaced, const FBox& Replacement, uint32 Seed)
	{
		// Across the ground, between the longer side and the area, so reach and the room to walk stay.
		const auto Across = [](const FBox& InBox)
		{
			const auto Size = InBox.GetSize();
			return 0.5 * (FMath::Max(Size.X, Size.Y) + FMath::Sqrt(Size.X * Size.Y));
		};
		const auto Width = Across(Replacement);
		if (Width <= 0.0) return 1.0;
		constexpr float SmallestShare = 0.85f, LargestShare = 1.15f;
		return Across(Replaced) / Width
			* FRandomStream(HashCombineFast(Seed, RegionLookSizeSalt)).FRandRange(SmallestShare, LargestShare);
	}

	bool Grows(const FRegionSettings& Profile, uint32 Seed)
	{
		if (Profile.GroundCover >= 1.f) return true;
		return FRandomStream(HashCombineFast(Seed, RegionLookCoverSalt)).FRand() < Profile.GroundCover;
	}
}
