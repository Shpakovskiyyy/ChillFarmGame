#include "FaunaPlaces.h"

#include "TileGrid.h"


namespace FaunaPlacesPrivate
{
	// What a roll is for, so no two go by the same number.
	constexpr int32 TerritorySalt = 0x46415554;
	constexpr int32 AbsentSalt = 0x46415541;
	constexpr int32 HomeSalt = 0x46415548;
	constexpr int32 CountSalt = 0x46415543;
	constexpr int32 SeedSalt = 0x46415553;
	constexpr int32 HoursSalt = 0x4641554F;
	constexpr int32 LegSalt = 0x4641554C;
	constexpr int32 SpotSalt = 0x46415550;

	// A salt and a species in one number.
	constexpr int32 SpeciesStride = 131;

	// How many tiles of a cell are tried for a home. Water is patchier than land.
	constexpr int32 LandTries = 48;
	constexpr int32 WaterTries = 128;

	// A land home has at least this many tiles to walk to close by, so nothing lives in a gap between rocks.
	constexpr int32 MinRoomTiles = 14;
	constexpr int32 RoomRadius = 4;

	// A pond, not a ditch: this many water tiles around a swimmer's home.
	constexpr int32 PondRadius = 2;
	constexpr int32 MinPondTiles = 10;

	// How far a group's own hours are shifted, at most, in clock hours either way.
	constexpr float HourShift = 0.75f;

	constexpr float ShortestLegHours = 1.5f;
	constexpr float LongestLegHours = 3.5f;

	constexpr int32 SpotTries = 12;
	constexpr int32 CoverRadius = 12;
	// How much further from the farmer than they would flee from.
	constexpr int32 CoverRoomTiles = 3;

	int32 ToInt(float InRoll01, int32 InCount)
	{
		return FMath::Clamp(FMath::FloorToInt32(InRoll01 * InCount), 0, InCount - 1);
	}

	bool IsInHours(const FFaunaHours (&InHours)[2], float InHour)
	{
		return InHours[0].Contains(InHour) || InHours[1].Contains(InHour);
	}

	// Where a member may stand, apart from how far people are.
	bool IsFooting(const FFaunaGround& InGround, const FFaunaSpecies& InSpecies, const FIntPoint& InTile)
	{
		if (!FaunaGround::CanStand(InGround, InTile, FaunaPlaces::GetFooting(InSpecies))) return false;
		return InSpecies.Water != EFaunaWater::Shore || FaunaGround::HasWaterBeside(InGround, InTile);
	}
}


namespace FaunaPlaces
{
	float Roll(int32 InSeed, int32 InA, int32 InB, int32 InC)
	{
		// SplitMix64 over the four numbers.
		uint64 Value = 0x9E3779B97F4A7C15ull;
		for (const int32 Part : { InSeed, InA, InB, InC })
		{
			Value ^= static_cast<uint32>(Part);
			Value = (Value ^ (Value >> 30)) * 0xBF58476D1CE4E5B9ull;
			Value = (Value ^ (Value >> 27)) * 0x94D049BB133111EBull;
			Value ^= Value >> 31;
		}
		return static_cast<float>(Value >> 40) / static_cast<float>(1 << 24);
	}

	EFaunaFooting GetFooting(const FFaunaSpecies& InSpecies)
	{
		return InSpecies.Water == EFaunaWater::OnWater ? EFaunaFooting::Water : EFaunaFooting::Land;
	}

	bool Suits(const FFaunaGround& InGround, const FFaunaSpecies& InSpecies, const FIntPoint& InTile)
	{
		using namespace FaunaPlacesPrivate;

		if (!IsFooting(InGround, InSpecies, InTile)) return false;
		const auto& Tile = InGround.Grid.GetTile(InTile);
		if (!InSpecies.LivesIn(Tile.Biome) || Tile.Height > InSpecies.MaxLevel) return false;

		if (InSpecies.Water == EFaunaWater::OnWater)
		{
			if (FaunaGround::CountWater(InGround, InTile, PondRadius) < MinPondTiles) return false;
		}
		// Grazing ground: not a road, not bare rock.
		else if (Tile.Type != ETileType::Grass && Tile.Type != ETileType::Dirt && Tile.Type != ETileType::Sand)
		{
			return false;
		}
		return FaunaGround::IsClearOfPeople(InGround, InTile, InSpecies.KeepAwayTiles);
	}

	TOptional<FFaunaGroupPlan> GetGroup(const FFaunaGround& InGround, int32 InWorldSeed, int32 InDay, const FFaunaKey& InKey)
	{
		using namespace FaunaPlacesPrivate;

		if (!FaunaSpecies::GetAll().IsValidIndex(InKey.Species)) return {};
		const auto& Species = FaunaSpecies::GetAll()[InKey.Species];
		const int32 Salt = InKey.Species * SpeciesStride;
		const auto Cell = InKey.Cell;
		if (Roll(InWorldSeed, Cell.X, Cell.Y, TerritorySalt + Salt) >= Species.Chance) return {};
		const int32 DaySeed = InWorldSeed ^ (InDay * 73856093);
		if (Roll(DaySeed, Cell.X, Cell.Y, AbsentSalt + Salt) < AbsentShare) return {};

		const int32 Tries = Species.Water == EFaunaWater::DryLand ? LandTries : WaterTries;
		const auto Corner = Cell * CellTiles;
		for (int32 Try = 0; Try < Tries; ++Try)
		{
			const float Where = Roll(DaySeed, Cell.X, Cell.Y, HomeSalt + Salt + Try * SpeciesStride * SpeciesStride);
			const int32 Index = ToInt(Where, CellTiles * CellTiles);
			const auto Tile = Corner + FIntPoint(Index % CellTiles, Index / CellTiles);
			if (!Suits(InGround, Species, Tile)) continue;

			if (Species.Water != EFaunaWater::OnWater)
			{
				FFaunaField Room;
				Room.Build(InGround, Tile, RoomRadius, EFaunaFooting::Land);
				if (Room.GetReached().Num() < MinRoomTiles) continue;
			}

			FFaunaGroupPlan Plan;
			Plan.Key = InKey;
			Plan.Home = Tile;
			Plan.Count = Species.MinCount + ToInt(Roll(DaySeed, Cell.X, Cell.Y, CountSalt + Salt), Species.MaxCount - Species.MinCount + 1);
			Plan.Seed = static_cast<uint32>(Roll(InWorldSeed, Cell.X, Cell.Y, SeedSalt + Salt) * MAX_int32);
			return Plan;
		}
		return {};
	}

	EFaunaActivity GetActivity(const FFaunaSpecies& InSpecies, uint32 InGroupSeed, const FFaunaMoment& InMoment)
	{
		using namespace FaunaPlacesPrivate;

		const auto Season = FarmCalendar::GetSeason(InMoment.Day);
		if (!InSpecies.IsAboutIn(Season)) return EFaunaActivity::Away;
		if (InSpecies.SharedHours)
		{
			return WildlifeRules::IsActive(*InSpecies.SharedHours, Season, InMoment.Hour, InMoment.bRaining)
				? EFaunaActivity::Busy : EFaunaActivity::Away;
		}

		const float Shift = (Roll(static_cast<int32>(InGroupSeed), InMoment.Day, 0, HoursSalt) * 2.f - 1.f) * HourShift;
		// The day's first and last hours stay inside the day, however the group is shifted.
		const float Hour = FMath::Clamp(InMoment.Hour + Shift, FarmCalendar::DayStartHour, FarmCalendar::DayEndHour - KINDA_SMALL_NUMBER * 100.f);
		if (!IsInHours(InSpecies.Out, Hour)) return EFaunaActivity::Away;
		return IsInHours(InSpecies.Feeding, Hour) ? EFaunaActivity::Busy : EFaunaActivity::Resting;
	}

	int32 GetLeg(uint32 InGroupSeed, int32 InDay, float InHour)
	{
		using namespace FaunaPlacesPrivate;

		float End = FarmCalendar::DayStartHour;
		int32 Leg = 0;
		while (true)
		{
			End += FMath::Lerp(ShortestLegHours, LongestLegHours, Roll(static_cast<int32>(InGroupSeed), InDay, Leg, LegSalt));
			if (InHour < End || End >= FarmCalendar::DayEndHour) return Leg;
			++Leg;
		}
	}

	FIntPoint GetSpot(const FFaunaGround& InGround, const FFaunaGroupPlan& InPlan, int32 InDay, int32 InLeg)
	{
		using namespace FaunaPlacesPrivate;

		if (InLeg <= 0 || !FaunaSpecies::GetAll().IsValidIndex(InPlan.Key.Species)) return InPlan.Home;
		const auto& Species = FaunaSpecies::GetAll()[InPlan.Key.Species];

		FFaunaField Field;
		Field.Build(InGround, InPlan.Home, Species.RangeTiles, GetFooting(Species));
		const auto Reached = Field.GetReached();
		if (Reached.IsEmpty()) return InPlan.Home;

		for (int32 Try = 0; Try < SpotTries; ++Try)
		{
			const float Where = Roll(static_cast<int32>(InPlan.Seed), InDay, InLeg, SpotSalt + Try);
			const auto Tile = Reached[ToInt(Where, Reached.Num())];
			if (IsFooting(InGround, Species, Tile) && FaunaGround::IsClearOfPeople(InGround, Tile, Species.KeepAwayTiles)) return Tile;
		}
		return InPlan.Home;
	}

	bool IsCover(const FFaunaGround& InGround, const FFaunaSpecies& InSpecies, const FIntPoint& InTile)
	{
		if (!FaunaPlacesPrivate::IsFooting(InGround, InSpecies, InTile)) return false;
		switch (InSpecies.Water)
		{
		// Land beside it: in the lee of the bank.
		case EFaunaWater::OnWater: return FaunaGround::CountWater(InGround, InTile, 1) < 9;
		case EFaunaWater::Shore: return true;
		default: return FaunaGround::HasCover(InGround, InTile);
		}
	}

	FIntPoint GetCover(const FFaunaGround& InGround, const FFaunaSpecies& InSpecies, const FIntPoint& InFrom, const TOptional<FVector2D>& InFarmer)
	{
		const auto& Layout = InGround.Grid.GetLayout();
		const auto ToFarmer = [&](const FIntPoint& InTile)
		{
			return InFarmer ? FVector2D::Distance(FVector2D(Layout.TileCenter(InTile)), *InFarmer) : TNumericLimits<double>::Max();
		};
		// Never closer to the farmer on the way, but a group that is near already can still walk off.
		const auto Closest = FMath::Min<double>(InSpecies.WalkScare, ToFarmer(InFrom));
		FFaunaField Field;
		Field.Build(InGround, InFrom, FaunaPlacesPrivate::CoverRadius, GetFooting(InSpecies),
			[&](const FIntPoint& InTile) { return ToFarmer(InTile) < Closest; });
		// The others stand around the tile, so it needs room.
		const auto Least = InSpecies.WalkScare + FaunaPlacesPrivate::CoverRoomTiles * Layout.TileSize;
		for (const auto& Tile : Field.GetReached())
		{
			if (ToFarmer(Tile) >= Least && IsCover(InGround, InSpecies, Tile)) return Tile;
		}
		return InFrom;
	}
}
