#pragma once

#include "CoreMinimal.h"
#include "FruitTree.h"

#include "Orchard.generated.h"

// What a fruit tree bears. At global scope: the header tool cannot reflect a type declared inside a
// namespace, and the save will store the kind by name. More kinds come with data assets later; the
// enum stays the save identity.
UENUM()
enum class EOrchardFruit : uint8
{
	None,
	Apple,
	Pear,
};

// One tree as state and as save: what it is, the seasons it bears in, its own counts.
struct FOrchardTree
{
	EOrchardFruit Kind = EOrchardFruit::None;

	// Bits from ShopStock::SeasonBit, like FShopItem::SeasonMask. A tree bears in the seasons its
	// mask has.
	uint8 SeasonMask = 0;

	// The tree rules' own state: age, fruit, days since the last fruit.
	FFruitTreeState State;
};

// What a save carries: every tree by tile. A load replaces the whole map, like
// UFarmlandRevertSubsystem::SetTracked.
struct FOrchardSave
{
	TMap<FIntPoint, FOrchardTree> Trees;
};

// The farm's fruit trees, held by tile: planting, the night, picking.
//
// Pure rules and state, no world needed. The night of a day is one Night(InDay) call per tree, with
// the season judged from that day: a tree is in season when its mask has the season of the night,
// and FruitTree::NextDay grows or drops the fruit accordingly. Picking takes all of a tree's fruit.
class CHILLFARMGAME_API FOrchard
{
public:
	// False when a tree already stands on the tile or the kind is None. No grid validation here:
	// the subsystem that owns the world validates tiles later.
	bool Plant(const FIntPoint& InTile, EOrchardFruit InKind, uint8 InSeasonMask);

	// The night ending one day, for every tree. Trees are independent: the map's order does not
	// matter.
	void Night(int32 InDay);

	// The fruit of one tree taken, leaving none; 0 with no tree.
	int32 PickAt(const FIntPoint& InTile);

	// Every tree's fruit taken, counted per kind; kinds with no fruit are left out of the map.
	TMap<EOrchardFruit, int32> PickAll();

	// Whether a tree was there and is gone.
	bool Remove(const FIntPoint& InTile);

	// Read-only: the fruit a tree holds without taking it; 0 with no tree.
	int32 FruitAt(const FIntPoint& InTile) const;

	// Read-only view of everything a save carries.
	const FOrchardSave& GetSave() const { return Save; }

	// Replaces every tree with the saved ones (loading a save).
	void Load(const FOrchardSave& InSave) { Save = InSave; }

private:
	FOrchardSave Save;
};
