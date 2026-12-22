#include "SmithyOrders.h"

bool FSmithyOrders::Order(EFarmTool InTool, int32 InLevel, int32 InDay, float InClockHour, FWallet& InWallet)
{
	if (!ShopHours::IsOpen(InDay, InClockHour, Hours)) return false;
	if (Pending.HasPending()) return false;

	const int32 Level = FMath::Clamp(InLevel, 0, ToolUpgrade::MaxLevel);
	const int32 Cost = ToolUpgrade::GetNextCost(Level);
	if (Cost <= 0) return false; // the top level: there is nothing to buy
	if (!InWallet.Spend(Cost)) return false;

	int32 DueDay = InDay + Level + 1;
	while (ShopHours::GetWeekday(DueDay) == Hours.ClosedWeekday) ++DueDay;

	Pending.Tool = InTool;
	Pending.Level = Level + 1;
	Pending.DueDay = DueDay;
	return true;
}

bool FSmithyOrders::Collect(int32 InDay, float InClockHour, EFarmTool& OutTool, int32& OutLevel)
{
	if (!Pending.HasPending()) return false;
	if (!ShopHours::IsOpen(InDay, InClockHour, Hours)) return false;
	if (InDay < Pending.DueDay) return false;

	OutTool = Pending.Tool;
	OutLevel = Pending.Level;
	Pending = SmithyOrders::FPendingOrder();
	return true;
}

bool FSmithyOrders::Repair(FToolWear& InWear, int32 InDay, float InClockHour, FWallet& InWallet)
{
	if (!ShopHours::IsOpen(InDay, InClockHour, Hours)) return false;
	const int32 Cost = InWear.RepairCost();
	if (Cost <= 0) return false; // nothing to repair
	if (!InWallet.Spend(Cost)) return false;

	InWear.Repair();
	return true;
}

bool FSmithyOrders::HasPendingOrder() const
{
	return Pending.HasPending();
}

int32 FSmithyOrders::GetDueDay() const
{
	return Pending.DueDay;
}

SmithyOrders::FPendingOrder FSmithyOrders::MakeSave() const
{
	return Pending;
}

void FSmithyOrders::LoadSave(const SmithyOrders::FPendingOrder& InSaved)
{
	Pending = InSaved;
}
