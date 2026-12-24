#include "MineFloor.h"

#include "OreHits.h"


namespace MineFloor
{
	namespace
	{
		constexpr uint32 TileSalt = 0x4D494E45;
		constexpr uint32 RockSalt = 0x524F434B;

		FRandomStream MakeDayStream(int32 InSeed, int32 InDay, uint32 InSalt)
		{
			return FRandomStream(static_cast<int32>(HashCombineFast(MurmurFinalize32(static_cast<uint32>(InSeed) ^ InSalt), static_cast<uint32>(InDay))));
		}
	}

	TArray<FIntPoint> GetRockTiles(int32 InSeed, int32 InDay)
	{
		TArray<FIntPoint> Free;
		for (int32 Y = -HalfDepth; Y <= HalfDepth; ++Y)
		{
			for (int32 X = -HalfWidth; X <= HalfWidth; ++X)
			{
				const FIntPoint Tile(X, Y);
				if (FMath::Max(FMath::Abs(X), FMath::Abs(Y)) > 1 && Tile != ClayTile) Free.Add(Tile);
			}
		}

		auto Random = MakeDayStream(InSeed, InDay, TileSalt);
		TArray<FIntPoint> Tiles;
		for (int32 Rock = 0; Rock < NumRocks; ++Rock)
		{
			const int32 Pick = Random.RandRange(0, Free.Num() - 1);
			Tiles.Add(Free[Pick]);
			Free.RemoveAtSwap(Pick);
		}
		return Tiles;
	}

	FMineRun MakeRun(int32 InSeed, int32 InDay)
	{
		constexpr int32 Percent = 100;
		auto Random = MakeDayStream(InSeed, InDay, RockSalt);
		FMineRun Run;
		for (int32 Rock = 0; Rock < NumRocks; ++Rock)
		{
			const int32 Size = Random.RandRange(OreHits::MinStep, OreHits::MaxStep);
			if (Random.RandRange(1, GemOneIn) != 1)
			{
				Run.AddRock(Size);
				continue;
			}

			// As rare as in the gem rocks on the map (GemRocks::FindInSeed).
			const int32 ClarityRoll = Random.RandRange(0, Percent - 1);
			const int32 CaratRoll = Random.RandRange(0, Percent - 1);
			const int32 Clarity = ClarityRoll < 50 ? 0 : ClarityRoll < 80 ? 1 : ClarityRoll < 95 ? 2 : 3;
			Run.AddGemRock(Size, CaratRoll < 60 ? 1 : CaratRoll < 90 ? 2 : 3, Clarity);
		}
		return Run;
	}
}
