#include "SelfSeeding.h"

#include "WeatherRules.h"


namespace SelfSeeding
{
	bool IsSown(int32 InSeed, int32 InDay, const FIntPoint& InFrom, const FIntPoint& InTo)
	{
		const auto Offset = InTo - InFrom;
		const int32 Distance = FMath::Abs(Offset.X) + FMath::Abs(Offset.Y);
		if (Distance > 1) return false;

		// Both tiles go into the salt: two crops beside one tile roll on their own.
		const uint32 From = (static_cast<uint32>(InFrom.X) * 73856093u) ^ (static_cast<uint32>(InFrom.Y) * 19349663u);
		const uint32 To = (static_cast<uint32>(InTo.X) * 83492791u) ^ (static_cast<uint32>(InTo.Y) * 50331653u);
		const uint32 Salt = HashCombineFast(From, To) ^ 0x53454544u;
		const int32 Chance = Distance == 0 ? OwnTileChancePercent : BesideChancePercent;
		return WeatherRules::Roll01(InSeed, InDay, Salt) < static_cast<float>(Chance) / 100.f;
	}

	TMap<FIntPoint, const UCropType*> GetSown(int32 InSeed, int32 InDay, const TMap<FIntPoint, const UCropType*>& InFallen,
		TFunctionRef<bool(const FIntPoint&)> InCanTake)
	{
		// In tile order: the order of the map depends on when things were planted, and a load changes it.
		TArray<FIntPoint> Fallen;
		InFallen.GetKeys(Fallen);
		Fallen.Sort([](const FIntPoint& InA, const FIntPoint& InB) { return InA.Y != InB.Y ? InA.Y < InB.Y : InA.X < InB.X; });

		TMap<FIntPoint, const UCropType*> Sown;
		const auto Sow = [&](const FIntPoint& InFrom, const FIntPoint& InTo)
		{
			if (Sown.Contains(InTo) || !IsSown(InSeed, InDay, InFrom, InTo) || !InCanTake(InTo)) return;
			Sown.Add(InTo, InFallen[InFrom]);
		};
		for (const auto& Tile : Fallen) Sow(Tile, Tile);
		const FIntPoint Sides[] = { FIntPoint(0, -1), FIntPoint(-1, 0), FIntPoint(1, 0), FIntPoint(0, 1) };
		for (const auto& Tile : Fallen)
		{
			for (const auto& Side : Sides) Sow(Tile, Tile + Side);
		}
		return Sown;
	}
}
