#pragma once

#include "CoreMinimal.h"
#include "FarmTool.h"
#include "ShopHours.h"
#include "ToolUpgrade.h"
#include "ToolWear.h"
#include "Wallet.h"

namespace SmithyOrders
{
	// What a save carries: the one pending order, or nothing. Plain struct, like
	// FarmlandRevert::FNeglectedTile; wiring it into the reflected save would need it as a
	// global-scope USTRUCT.
	struct FPendingOrder
	{
		EFarmTool Tool = EFarmTool::Hand;
		int32 Level = -1;   // the level the order gives; -1 means nothing is pending
		int32 DueDay = -1;  // the day it can be collected; <= 0 means nothing is pending

		bool HasPending() const { return Level >= 0; }
	};
}

// One upgrade at a time. Order pays up front and sets the due day; Collect hands over the
// level and clears the order; Repair is paid and done at once while the shop is open.
struct CHILLFARMGAME_API FSmithyOrders
{
	// The smithy's hours; defaults are FShopHours' (9..17, closed weekday 6).
	FShopHours Hours;

	// Orders the upgrade from InLevel (clamped like ToolUpgrade, so a negative level orders
	// level 1). Fails, changing nothing, when shut, when an order is pending, at or above
	// ToolUpgrade::MaxLevel, or when Wallet cannot pay ToolUpgrade::GetNextCost(InLevel). On
	// success the gold goes down by the cost and the due day is the order day + InLevel + 1,
	// moved off the closed weekday.
	bool Order(EFarmTool InTool, int32 InLevel, int32 InDay, float InClockHour, FWallet& InWallet);

	// Hands over the pending order on or after its due day while the shop is open. Fails and
	// changes nothing otherwise. OutTool/OutLevel are written only on success.
	bool Collect(int32 InDay, float InClockHour, EFarmTool& OutTool, int32& OutLevel);

	// Pays and repairs at once. Fails, changing nothing, when shut, when RepairCost is 0
	// (nothing to repair) or when the wallet is short. On success the gold goes down by the
	// cost and the wear is full.
	bool Repair(FToolWear& InWear, int32 InDay, float InClockHour, FWallet& InWallet);

	bool HasPendingOrder() const;

	// The due day of the pending order, -1 when none.
	int32 GetDueDay() const;

	// Save struct in and out.
	SmithyOrders::FPendingOrder MakeSave() const;
	void LoadSave(const SmithyOrders::FPendingOrder& InSaved);

private:
	SmithyOrders::FPendingOrder Pending;
};
