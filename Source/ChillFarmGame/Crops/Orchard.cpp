#include "Orchard.h"

#include "FarmCalendar.h"
#include "ShopStock.h"

bool FOrchard::Plant(const FIntPoint& InTile, EOrchardFruit InKind, uint8 InSeasonMask)
{
	if (InKind == EOrchardFruit::None) return false;
	if (Save.Trees.Contains(InTile)) return false;

	auto& Tree = Save.Trees.Add(InTile);
	Tree.Kind = InKind;
	Tree.SeasonMask = InSeasonMask;
	Tree.State = FFruitTreeState();
	return true;
}

void FOrchard::Night(int32 InDay)
{
	const uint8 TodayBit = ShopStock::SeasonBit(FarmCalendar::GetSeason(InDay));

	for (auto& Pair : Save.Trees)
	{
		auto& Tree = Pair.Value;
		const auto bInSeason = (Tree.SeasonMask & TodayBit) != 0;
		FruitTree::NextDay(Tree.State, bInSeason);
	}
}

int32 FOrchard::PickAt(const FIntPoint& InTile)
{
	auto* Found = Save.Trees.Find(InTile);
	if (!Found) return 0;
	return FruitTree::Pick(Found->State);
}

TMap<EOrchardFruit, int32> FOrchard::PickAll()
{
	TMap<EOrchardFruit, int32> Picked;
	for (auto& Pair : Save.Trees)
	{
		const int32 Taken = FruitTree::Pick(Pair.Value.State);
		if (Taken > 0) Picked.FindOrAdd(Pair.Value.Kind) += Taken;
	}
	return Picked;
}

bool FOrchard::Remove(const FIntPoint& InTile)
{
	return Save.Trees.Remove(InTile) > 0;
}

int32 FOrchard::FruitAt(const FIntPoint& InTile) const
{
	const auto* Found = Save.Trees.Find(InTile);
	return Found ? Found->State.Fruit : 0;
}
