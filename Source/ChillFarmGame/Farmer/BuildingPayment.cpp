#include "BuildingPayment.h"

#include "BuildingCost.h"
#include "CraftBook.h"
#include "FarmerComponent.h"


namespace BuildingPayment
{
	bool CanPay(const UFarmerComponent& InFarmer, int32 InTier)
	{
		const auto Wood = FItemKey::OfGoods(UCraftBook::Get().FindItem(UCraftBook::WoodId));
		return BuildingCost::CanAfford(InTier, InFarmer.GetMoney(), InFarmer.GetInventory().Count(Wood));
	}

	bool Pay(UFarmerComponent& InFarmer, int32 InTier)
	{
		// Both were just checked, so neither half can fail.
		if (!CanPay(InFarmer, InTier) || !InFarmer.TrySpend(BuildingCost::Gold(InTier))) return false;
		return InFarmer.RemoveItem(FItemKey::OfGoods(UCraftBook::Get().FindItem(UCraftBook::WoodId)), BuildingCost::Wood(InTier));
	}
}
