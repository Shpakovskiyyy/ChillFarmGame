#include "VillageGardens.h"

#include "CropBook.h"
#include "CropType.h"
#include "FarmCalendar.h"
#include "TileGrid.h"

namespace VillageGardensPrivate
{
	// 0..1, the same for the same numbers.
	float Roll(int32 InSeed, const FIntPoint& InPlace, int32 InSalt)
	{
		return FRandomStream(static_cast<int32>(HashCombine(HashCombine(GetTypeHash(InSeed), GetTypeHash(InPlace)), GetTypeHash(InSalt)))).GetFraction();
	}

	// The first tile of the garden each tile belongs to, by rows. Gardens are apart when no sides touch.
	TMap<FIntPoint, FIntPoint> FindGardens(TConstArrayView<FIntPoint> InTiles)
	{
		const TSet<FIntPoint> All(InTiles);
		TMap<FIntPoint, FIntPoint> Result;
		for (const auto& Start : InTiles)
		{
			if (Result.Contains(Start)) continue;
			TArray<FIntPoint> Garden = { Start };
			TSet<FIntPoint> Seen = { Start };
			auto First = Start;
			for (int32 Head = 0; Head < Garden.Num(); ++Head)
			{
				const auto Tile = Garden[Head];
				if (Tile.Y < First.Y || (Tile.Y == First.Y && Tile.X < First.X)) First = Tile;
				for (const auto& Offset : FTileGrid::GetCardinalOffsets())
				{
					const auto Next = Tile + Offset;
					if (!All.Contains(Next) || Seen.Contains(Next)) continue;
					Seen.Add(Next);
					Garden.Add(Next);
				}
			}
			for (const auto& Tile : Garden) Result.Add(Tile, First);
		}
		return Result;
	}
}

TArray<FGardenCrop> VillageGardens::Plant(TConstArrayView<FIntPoint> InGardens, int32 InDay, int32 InSeed)
{
	using namespace VillageGardensPrivate;

	const auto Season = FarmCalendar::GetSeason(InDay);
	TArray<const UCropType*> Kinds;
	for (const auto& Crop : UCropBook::Get().Crops)
	{
		// Grain is for fields.
		if (Crop && !Crop->bGrain && !Crop->Stages.IsEmpty() && Crop->GrowsIn(Season)) Kinds.Add(Crop);
	}
	if (Kinds.IsEmpty()) return {};

	enum ESalt : int32 { KindSalt = 1, LateSalt = 2, BareSalt = 3 };
	constexpr float BareShare = 0.12f;
	// The last to ripen do so this far into the season.
	constexpr float LatestRipe = 0.8f;
	constexpr float LatestStart = 0.2f;
	const int32 SeasonSeed = static_cast<int32>(HashCombine(GetTypeHash(InSeed), GetTypeHash((InDay - 1) / FarmCalendar::DaysPerSeason)));
	const float Passed = static_cast<float>(FarmCalendar::GetDayOfSeason(InDay) - 1) / FarmCalendar::DaysPerSeason;

	TArray<FGardenCrop> Result;
	for (const auto& Garden : FindGardens(InGardens))
	{
		const auto& Tile = Garden.Key;
		if (Roll(SeasonSeed, Tile, BareSalt) < BareShare) continue;

		const FIntPoint Row(Garden.Value.X, Tile.Y);
		const auto* Kind = Kinds[FMath::Min(FMath::FloorToInt32(Roll(SeasonSeed, Row, KindSalt) * Kinds.Num()), Kinds.Num() - 1)];
		const float Late = Roll(SeasonSeed, Row, LateSalt) * LatestStart;
		const float Growth = FMath::Clamp((Passed + LatestStart - Late) / LatestRipe, 0.f, 1.f);
		Result.Add({ Tile, Kind, FMath::Min(FMath::FloorToInt32(Growth * Kind->Stages.Num()), Kind->Stages.Num() - 1) });
	}
	return Result;
}
