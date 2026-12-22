#include "ItemRules.h"

#include "CropType.h"
#include "ItemType.h"
#include "PreserveJar.h"

#define LOCTEXT_NAMESPACE "ItemRules"


namespace ItemRules
{
	FText GetName(const FItemKey& InItem)
	{
		if (!InItem.IsValid()) return FText::GetEmpty();
		switch (InItem.Kind)
		{
			case EItemKind::Seed:      return FText::Format(LOCTEXT("Seeds", "{0} seeds"), InItem.Crop->DisplayName);
			case EItemKind::Produce:   return InItem.Crop->DisplayName;
			case EItemKind::Goods:     return InItem.Item->DisplayName;
			case EItemKind::Preserves: return FText::Format(LOCTEXT("Preserves", "{0} preserves"), InItem.Crop->DisplayName);
		}
		return FText::GetEmpty();
	}

	int32 GetSellPrice(const FItemKey& InItem)
	{
		if (!InItem.IsValid()) return 0;
		switch (InItem.Kind)
		{
			case EItemKind::Seed:      return 0;
			case EItemKind::Produce:   return FMath::Max(0, InItem.Crop->SellPrice);
			case EItemKind::Goods:     return FMath::Max(0, InItem.Item->SellPrice);
			case EItemKind::Preserves: return PreserveJar::GetValue(InItem.Crop->SellPrice);
		}
		return 0;
	}

	bool ShipsWithAll(const FItemKey& InItem)
	{
		if (!CanShip(InItem)) return false;
		return InItem.Kind != EItemKind::Goods || InItem.Item->bShipWithAll;
	}

	bool CanShip(const FItemKey& InItem)
	{
		if (!InItem.IsValid() || InItem.Kind == EItemKind::Seed) return false;
		// Produce always could be, whatever its price.
		return InItem.Kind == EItemKind::Produce || GetSellPrice(InItem) > 0;
	}
}

#undef LOCTEXT_NAMESPACE
